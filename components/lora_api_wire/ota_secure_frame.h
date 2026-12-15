#pragma once
#include "ota_transport.h"
#include "crypto.h"
#include "discovery.h"
#include <memory>
#include <new>
namespace esphome::lora_api_wire::ota {
constexpr uint8_t OTA_VERSION=5;
// Reference endpoint. Input session keys MUST be unique per association/direction,
// and boot epochs durably allocated by the caller. OTA keys are derived
// with a separate domain and both full MACs and epochs. Never
// reconstruct this object with the same keys and epochs. Provisioning and
// route ownership belong to the trusted local runtime.
class OtaSecureFrame {
 public:
 OtaSecureFrame(const Mac &local,const Mac &peer,uint32_t local_boot,uint32_t peer_boot,const Key &tx,const Key &rx,bool gateway)
 :local_(local),peer_(peer),local_boot_(local_boot),peer_boot_(peer_boot),tx_(tx),rx_(rx),gateway_(gateway){
  valid_=nonzero(local)&&nonzero(peer)&&local!=peer&&local_boot&&peer_boot&&nonzero(tx)&&nonzero(rx)&&tx!=rx;
  if(valid_)valid_=derive(tx,local,peer,local_boot,peer_boot,gateway,tx_)&&derive(rx,peer,local,peer_boot,local_boot,!gateway,rx_);
 }
 OtaSecureFrame(const OtaSecureFrame &)=delete;OtaSecureFrame &operator=(const OtaSecureFrame &)=delete;
 bool node_session_for(const Mac &target)const{return valid_&&!gateway_&&local_==target;}
 bool gateway_session_for(const Mac &target)const{return valid_&&gateway_&&peer_==target;}
 // Request IDs belong to the association, not the lifetime of a sender.
 // A delayed authenticated STATUS must not match a newly armed job.
 uint32_t reserve_query(){return valid_&&query_!=UINT32_MAX?++query_:0;}
 bool send(const OtaMessage &m,Bytes &packet){
  Bytes plain;if(!valid_||seq_==UINT32_MAX||ota_uplink(m.op)==gateway_||!encode_message(m,plain))return false;
  Header h{local_,local_boot_,++seq_,0,1,OTA_VERSION};return seal(tx_,h,plain.data(),plain.size(),packet);
 }
 bool receive(const Bytes &packet,OtaMessage &m){
  Header h;Bytes plain;OtaMessage decoded;
  if(!valid_||!parse_header(packet,h)||h.version!=OTA_VERSION||h.count!=1||h.mac!=peer_||h.boot!=peer_boot_||h.seq<=last_)return false;
  if(!unseal(rx_,packet,h,plain)||!decode_message(plain,decoded)||ota_uplink(decoded.op)!=gateway_)return false;
  last_=h.seq;m=std::move(decoded);return true;
 }
 private:
 static bool derive(const Key &input,const Mac &from,const Mac &to,uint32_t from_boot,uint32_t to_boot,bool down,Key &key){
  const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!md)return false;
  Bytes domain{'L','A','P','-','O','T','A','-','v','1',uint8_t(down?1:2)};
  domain.insert(domain.end(),from.begin(),from.end());domain.insert(domain.end(),to.begin(),to.end());put32(domain,from_boot);put32(domain,to_boot);
  return mbedtls_md_hmac(md,input.data(),input.size(),domain.data(),domain.size(),key.data())==0;
 }
 Mac local_,peer_;uint32_t local_boot_,peer_boot_,seq_=0,last_=0,query_=0;Key tx_,rx_;bool gateway_,valid_=false;
};
// A separately provisioned per-node root protects OTA even if the ordinary
// shared radio root is compromised. Association headers (including both
// handshake sequences) are part of the KDF. One instance for the lifetime
// of an authenticated association; never recreate it for a paused transfer.
// This helper does not provision keys or allocate durable association epochs.
class IndividualOtaSession {
 public:
 IndividualOtaSession()=default;
 IndividualOtaSession(const IndividualOtaSession&)=delete;
 IndividualOtaSession& operator=(const IndividualOtaSession&)=delete;
 bool bind(const Association &a,const Key &individual,const Key &shared_radio_root,bool gateway){
  if(bound_||!a.valid||!nonzero(individual)||!nonzero(shared_radio_root)||individual==shared_radio_root||
     !nonzero(a.request.mac)||!nonzero(a.offer.mac)||a.request.mac==a.offer.mac||
     !a.request.boot||!a.offer.boot||!a.request.seq||!a.offer.seq)return false;
  Bytes domain{'L','A','P','-','O','T','A','-','I','N','D','-','v','1',0};
  for(const Header *h:{&a.request,&a.offer}){
   domain.insert(domain.end(),h->mac.begin(),h->mac.end());put32(domain,h->boot);put32(domain,h->seq);
  }
  Key down{},up{};const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!md)return false;
  domain[14]=1;if(mbedtls_md_hmac(md,individual.data(),individual.size(),domain.data(),domain.size(),down.data())!=0)return false;
  domain[14]=2;if(mbedtls_md_hmac(md,individual.data(),individual.size(),domain.data(),domain.size(),up.data())!=0)return false;
  const auto &local=gateway?a.offer:a.request;const auto &remote=gateway?a.request:a.offer;
  session_.reset(new(std::nothrow) OtaSecureFrame(local.mac,remote.mac,local.boot,remote.boot,gateway?down:up,gateway?up:down,gateway));
  if(!session_||!(gateway?session_->gateway_session_for(a.request.mac):session_->node_session_for(a.request.mac))){session_.reset();return false;}
  request_=a.request;offer_=a.offer;bound_=true;return true;
 }
 OtaSecureFrame *get(const Association &a){
  if(!bound_||!session_||!a.valid||!matches(a.request,request_)||!matches(a.offer,offer_))return nullptr;
  return session_.get();
 }
 // Retire permanently, including sequence state. Call only after adapters
 // referencing the session have been disarmed/destroyed.
 void retire(){bound_=true;session_.reset();}
 private:
 static bool matches(const Header &a,const Header &b){return a.mac==b.mac&&a.boot==b.boot&&a.seq==b.seq&&a.version==b.version&&a.count==b.count&&a.index==b.index;}
 Header request_{},offer_{};bool bound_=false;std::unique_ptr<OtaSecureFrame> session_;
};

}
