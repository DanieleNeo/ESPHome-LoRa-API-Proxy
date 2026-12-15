#pragma once
#include "ota_secure_frame.h"
#include <functional>
namespace esphome::lora_api_wire::ota {
// Single locally armed RX consumer per association. No radio packet can arm
// this route. Keep sequence/replay state across pause/resume on the SAME
// association; only a newly authenticated association can replace the keys.
// Local consumer must outlive the armed route and own any flash writer.
// Retain the returned session handle for as long as a staging/sender adapter
// borrows the frame; a renewed association must not dangle that reference.
class LocalOtaRxRoute {
 public:
 using SessionHandle=std::shared_ptr<OtaSecureFrame>;
 using Handler=std::function<void(OtaSecureFrame &,const OtaMessage &)>;
 template<class Bind> SessionHandle arm(const Association &a,const Phy &phy,Handler handler,Bind bind){
  if(handler_||!a.valid||!handler)return nullptr;
  if(!session_||!session_->get(a)){
   auto next=std::shared_ptr<IndividualOtaSession>(new(std::nothrow) IndividualOtaSession());
   if(!next||!bind(*next)||!next->get(a))return nullptr;
   session_=std::move(next);
  }
  phy_=phy;handler_=std::move(handler);return SessionHandle(session_,session_->get(a));
 }
 void disarm(){handler_={};}
 bool armed()const{return bool(handler_);}
 bool validate(const Association &a,const Phy &phy){
  if(!handler_)return false;
  if(!session_||!session_->get(a)||phy!=phy_){disarm();return false;}return true;
 }
 bool receive(const Association &a,const Phy &phy,const Bytes &packet){
  if(!validate(a,phy))return false;
  auto session=SessionHandle(session_,session_->get(a));OtaMessage m;if(!session->receive(packet,m))return false;
  // Copy the callback so a consumer can disarm itself safely. Consumers
  // must not replace the live association inside this synchronous callback.
  auto handler=handler_;handler(*session,m);return true;
 }
 private:
 std::shared_ptr<IndividualOtaSession> session_;Handler handler_;Phy phy_{};
};
}
