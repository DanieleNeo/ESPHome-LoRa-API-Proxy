#pragma once
#include "ota_boot.h"
#include "ota_rx_route.h"
namespace esphome::lora_api_wire::ota {
// Full signed-image identity and fresh boot challenge are echoed over the
// individual OTA session. This is reachability evidence, not remote attestation.
struct BootHealthIdentity {
 uint64_t release=0;uint32_t size=0;Digest digest{};
 static BootHealthIdentity from(const Manifest &m){return {m.release,m.image_size,m.image_sha256};}
 bool valid()const{return release&&size&&nonzero(short_id(digest));}
 bool operator==(const BootHealthIdentity &b)const{return release==b.release&&size==b.size&&digest==b.digest;}
};
inline bool make_boot_health(OtaOp op,const BootHealthIdentity &i,uint64_t challenge,uint32_t query,OtaMessage &m){
 if((op!=OtaOp::BootChallenge&&op!=OtaOp::BootResponse)||!i.valid()||!challenge||!query)return false;
 m={};m.op=op;m.request=query;m.id=short_id(i.digest);for(unsigned n=0;n<8;++n)m.data.push_back(uint8_t(challenge>>(8*n)));
 for(unsigned n=0;n<8;++n)m.data.push_back(uint8_t(i.release>>(8*n)));
 put32(m.data,i.size);m.data.insert(m.data.end(),i.digest.begin(),i.digest.end());return true;
}
inline bool parse_boot_health(const OtaMessage &m,BootHealthIdentity &i,uint64_t &challenge){
 if((m.op!=OtaOp::BootChallenge&&m.op!=OtaOp::BootResponse)||m.data.size()!=52||m.index||!m.request)return false;
 BootHealthIdentity a{};const auto c=read_le(m.data.data(),8);a.release=read_le(m.data.data()+8,8);a.size=get32(m.data.data()+16);std::copy_n(m.data.begin()+20,32,a.digest.begin());
 if(!c||!a.valid()||short_id(a.digest)!=m.id)return false;
 i=a;challenge=c;return true;
}
// Caller supplies expected identity from an independently authorized manifest.
// Local RX route has already checked peer, association, AEAD and replay.
inline bool boot_health_response(const OtaMessage &request,const BootHealthIdentity &expected,bool gateway_ready,OtaMessage &reply){
 BootHealthIdentity actual;uint64_t c=0;
 return gateway_ready&&request.op==OtaOp::BootChallenge&&parse_boot_health(request,actual,c)&&actual==expected&&make_boot_health(OtaOp::BootResponse,expected,c,request.request,reply);
}
class BootHealthClient {
 public:
 static constexpr uint32_t RETRY_MS=5000, FRESH_MS=15000, DEADLINE_MS=180000;
 using Handle=LocalOtaRxRoute::SessionHandle;
 bool begin(Handle session,const BootHealthIdentity &identity,uint64_t challenge,uint32_t now){
  if(session_||!session||!identity.valid()||!challenge)return false;
  session_=std::move(session);identity_=identity;challenge_=challenge;start_=next_=now;sent_=received_=false;prepared_=outstanding_=0;return true;
 }
 void reset(){session_.reset();challenge_=0;sent_=received_=false;prepared_=outstanding_=0;}
 bool active()const{return bool(session_);}
 bool expired(uint32_t now)const{return !session_||uint32_t(now-start_)>=DEADLINE_MS;}
 bool prepare(uint32_t now,Bytes &frame){
  if(expired(now)||proof(now).challenge||int32_t(now-next_)<0)return false;
  next_=now+RETRY_MS;OtaMessage m;prepared_=session_->reserve_query();return make_boot_health(OtaOp::BootChallenge,identity_,challenge_,prepared_,m)&&session_->send(m,frame);
 }
 // Queued challenge may have been lost. Only an authenticated echo can prove
 // reachability; queue/driver completion alone cannot yield a proof.
 void queued(){sent_=true;outstanding_=prepared_;}
 bool accept(OtaSecureFrame &session,const OtaMessage &m,uint32_t now){
  BootHealthIdentity i;uint64_t c=0;
  if(expired(now)||!sent_||session_.get()!=&session||m.op!=OtaOp::BootResponse||m.request!=outstanding_||!parse_boot_health(m,i,c)||!(i==identity_)||c!=challenge_)return false;
  received_=true;received_at_=now;return true;
 }
 BootProof proof(uint32_t now)const{
  if(expired(now)||!received_||uint32_t(now-received_at_)>=FRESH_MS)return {};
  return {challenge_,association()};
 }
 // Local opaque token only. The pinned handle prevents address reuse while
 // live; never transmit or persist this value. Caller checks route validity.
 uint64_t association()const{return uint64_t(reinterpret_cast<uintptr_t>(session_.get()));}
 private:Handle session_;BootHealthIdentity identity_{};uint64_t challenge_=0;uint32_t start_=0,next_=0,received_at_=0,prepared_=0,outstanding_=0;bool sent_=false,received_=false;
};
}
