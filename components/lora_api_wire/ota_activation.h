#pragma once
#include "ota_installed.h"
namespace esphome::lora_api_wire::ota {
// An activation is a request, never proof of a restart or installation.
// Exact signed-manifest identity, bound to the individual authenticated route.
inline bool make_activation(const BootHealthIdentity &identity,uint64_t nonce,uint32_t query,OtaMessage &m){
 if(!make_boot_health(OtaOp::BootChallenge,identity,nonce,query,m))return false;
 m.op=OtaOp::Activate;return true;
}
inline bool matches_activation(const OtaMessage &m,const BootHealthIdentity &expected){
 if(m.op!=OtaOp::Activate)return false;
 auto copy=m;copy.op=OtaOp::BootChallenge;BootHealthIdentity actual{};uint64_t nonce=0;
 return parse_boot_health(copy,actual,nonce)&&actual==expected;
}
// One-shot local authorization. RX only records intent; no flash/restart in RX.
class ActivationPermit {
 public:
 static constexpr uint32_t WINDOW_MS=60000;
 bool arm(const BootHealthIdentity &i,uint32_t now){if(active_||!i.valid())return false;identity_=i;start_=now;active_=true;pending_=false;return true;}
 bool accept(const OtaMessage &m,uint32_t now){if(!live(now)||pending_||!matches_activation(m,identity_))return false;pending_=true;return true;}
 bool live(uint32_t now)const{return active_&&uint32_t(now-start_)<WINDOW_MS;}
 bool pending()const{return pending_;}
 bool active()const{return active_;}
 void reset(){active_=pending_=false;}
 private:BootHealthIdentity identity_{};uint32_t start_=0;bool active_=false,pending_=false;
};
}
