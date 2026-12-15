#pragma once
#include "ota_boot_health.h"
namespace esphome::lora_api_wire::ota {
// Separate from boot reachability: the digest here covers the *signed manifest*,
// not just the image. Only the trusted boot owner may provide a confirmed one.
template<class Crypto> bool installed_identity(const SignedManifest &signed_manifest,Crypto &crypto,BootHealthIdentity &out){
 Manifest m{};Digest d{};if(!decode(signed_manifest.data(),signed_manifest.size(),m)||!crypto.sha256(signed_manifest.data(),signed_manifest.size(),d))return false;
 out={m.release,m.image_size,d};return out.valid();
}
inline bool make_installed(OtaOp op,const BootHealthIdentity &i,uint64_t nonce,uint32_t q,OtaMessage &m){
 if(op!=OtaOp::InstalledQuery&&op!=OtaOp::InstalledReport)return false;
 if(!make_boot_health(OtaOp::BootChallenge,i,nonce,q,m))return false;
 m.op=op;return true;
}
inline bool parse_installed(const OtaMessage &m,BootHealthIdentity &i,uint64_t &nonce){
 if(m.op!=OtaOp::InstalledQuery&&m.op!=OtaOp::InstalledReport)return false;
 auto copy=m;copy.op=OtaOp::BootChallenge;return parse_boot_health(copy,i,nonce);
}
inline bool installed_response(const OtaMessage &m,const BootHealthIdentity &installed,OtaMessage &reply){
 BootHealthIdentity actual{};uint64_t nonce=0;
 return m.op==OtaOp::InstalledQuery&&parse_installed(m,actual,nonce)&&actual==installed&&make_installed(OtaOp::InstalledReport,installed,nonce,m.request,reply);
}
class InstalledClient {
 public:
 static constexpr uint32_t DEADLINE_MS=120000, RETRY_MS=5000;
 bool begin(LocalOtaRxRoute::SessionHandle session,const BootHealthIdentity &expected,uint64_t nonce,uint32_t now){
  if(session_||!session||!expected.valid()||!nonce)return false;
  session_=std::move(session);expected_=expected;nonce_=nonce;started_=next_=now;query_=0;verified_=false;return true;
 }
 void reset(){session_.reset();nonce_=0;query_=0;verified_=false;}
 bool active()const{return bool(session_);}
 bool expired(uint32_t now)const{return !session_||uint32_t(now-started_)>=DEADLINE_MS;}
 bool prepare(uint32_t now,Bytes &frame){
  if(expired(now)||verified_||int32_t(now-next_)<0)return false;
  next_=now+RETRY_MS;OtaMessage m;query_=session_->reserve_query();return make_installed(OtaOp::InstalledQuery,expected_,nonce_,query_,m)&&session_->send(m,frame);
 }
 bool accept(OtaSecureFrame &session,const OtaMessage &m,uint32_t now){
  BootHealthIdentity actual{};uint64_t nonce=0;
  if(expired(now)||verified_||session_.get()!=&session||m.op!=OtaOp::InstalledReport||!query_||m.request!=query_||!parse_installed(m,actual,nonce)||!(actual==expected_)||nonce!=nonce_)return false;
  verified_=true;return true;
 }
 bool consume(const BootHealthIdentity &expected,uint32_t now){
  if(expired(now)||!verified_||!(expected==expected_))return false;
  reset();return true;
 }
 private:
 LocalOtaRxRoute::SessionHandle session_;BootHealthIdentity expected_{};uint64_t nonce_=0;uint32_t started_=0,next_=0,query_=0;bool verified_=false;
};
}
