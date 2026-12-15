#pragma once
#include "ota_secure_frame.h"
namespace esphome::lora_api_wire::ota {
// Fixed, local provisioning catalog. No radio command can install a root.
// A partially configured, duplicated or shared root fails closed globally.
class OtaCredentialCatalog {
 public:
 static constexpr unsigned MAX=8;
 void set_mac_byte(unsigned slot,unsigned index,uint8_t value){if(slot<MAX&&index<6){entries_[slot].mac_mask|=uint8_t(1u<<index);entries_[slot].mac[index]=value;}}
 void set_key_byte(unsigned slot,unsigned index,uint8_t value){if(slot<MAX&&index<32){entries_[slot].key_mask|=uint32_t(1u)<<index;entries_[slot].key[index]=value;}}
 bool valid(const Key &shared)const{
  if(!nonzero(shared))return false;
  for(unsigned i=0;i<MAX;++i){const auto &a=entries_[i];if(!a.configured())continue;
   if(a.mac_mask!=0x3f||a.key_mask!=UINT32_MAX||!nonzero(a.mac)||(a.mac[0]&1)||!nonzero(a.key)||a.key==shared)return false;
   for(unsigned j=0;j<i;++j){const auto &b=entries_[j];if(b.configured()&&(a.mac==b.mac||a.key==b.key))return false;}
  }return true;
 }
 bool uses_root(const Key &key)const{for(const auto &e:entries_)if(e.configured()&&e.key==key)return true;return false;}
 bool contains(const Mac &mac,const Key &shared)const{if(!valid(shared))return false;for(const auto &e:entries_)if(e.configured()&&e.mac==mac)return true;return false;}
 bool bind(const Association &a,const Key &shared,IndividualOtaSession &session)const{
  if(!a.valid||!valid(shared))return false;
  for(const auto &e:entries_)if(e.configured()&&e.mac==a.request.mac)return session.bind(a,e.key,shared,true);
  return false;
 }
 private:
 struct Entry{Mac mac{};Key key{};uint32_t key_mask=0;uint8_t mac_mask=0;bool configured()const{return key_mask||mac_mask;}};std::array<Entry,MAX> entries_{};
};
// Node owns only its own provisioned root. No default or fallback to the
// shared radio root; this configuration is deliberately optional and inert
// until a trusted local OTA owner binds the live association.
class OtaNodeCredential {
 public:
 void set_key_byte(unsigned index,uint8_t value){if(index<32){key_[index]=value;mask_|=uint32_t(1u)<<index;}}
 bool bind(const Association &a,const Key &shared,IndividualOtaSession &session)const{return mask_==UINT32_MAX&&session.bind(a,key_,shared,false);}
 // Domain-separated PRF on the durable radio epoch. Unlike esp_random() on
 // a radio-only board, this does not presume the internal RF/ADC entropy
 // source is active. Rotate the individual root after any epoch reset.
 bool boot_challenge(const Mac &mac,uint32_t epoch,const Key &shared,uint64_t &out)const{
  out=0;if(mask_!=UINT32_MAX||!epoch||!nonzero(key_)||key_==shared||!nonzero(mac)||(mac[0]&1))return false;
  std::array<uint8_t,24> context{'L','A','P','-','O','T','A','-','B','O','O','T','-','1'};
  std::copy(mac.begin(),mac.end(),context.begin()+14);
  for(unsigned i=0;i<4;i++)context[20+i]=uint8_t(epoch>>(8*i));
  Key digest{};const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if(!md||mbedtls_md_hmac(md,key_.data(),key_.size(),context.data(),context.size(),digest.data())!=0)return false;
  out=read_le(digest.data(),8);return out!=0;
 }
 private:Key key_{};uint32_t mask_=0;
};
}
