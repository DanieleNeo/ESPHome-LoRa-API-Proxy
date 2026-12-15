#pragma once
#include "ota_secure_frame.h"
#include "ota_package_store.h"
namespace esphome::lora_api_wire::ota {
// Gateway adapter for a single externally authorized and pinned session.
// Local scheduler offers the prepared frame to OtaTxSlot, waits for actual
// driver completion and reports the result. RX deadline belongs to the
// scheduler (duty-cycle waits and ordinary traffic are not transmission loss).
// Never automatically changes PHY, acquires ownership or bypasses airtime.
class PackedSendRuntime {
 public:
 PackedSendRuntime()=default;PackedSendRuntime(const PackedSendRuntime&)=delete;PackedSendRuntime& operator=(const PackedSendRuntime&)=delete;
 template<class Crypto> bool arm(OtaSecureFrame &session,const uint8_t *p,size_t n,Crypto &crypto,const UpdatePackage &package){
  Manifest m;if(session_||!decode(p,n,m)||!session.gateway_session_for(m.target)||!sender_.begin(p,n,crypto,package))return false;
  session_=&session;return true;
 }
 // The bundle stays pinned even if its catalogue entry is atomically replaced.
 template<class Crypto> bool arm_bundle(OtaSecureFrame &session,std::shared_ptr<const FirmwareBundle> bundle,Crypto &crypto,uint32_t installed_size,const Digest &installed_hash){
  if(!bundle||!arm(session,bundle->manifest().data(),bundle->manifest().size(),crypto,bundle->select(installed_size,installed_hash)))return false;
  bundle_=std::move(bundle);return true;
 }
 const Bytes *prepare(){
  if(!session_||waiting_||fault_)return nullptr;
  if(!frame_.empty())return &frame_;
  OtaMessage m;if(!sender_.next(m))return nullptr;
  query_=m.op==OtaOp::Poll||m.op==OtaOp::Finish;
  if(query_){m.request=session_->reserve_query();if(!sender_.assign_query(m.request)){fault_=true;return nullptr;}}
  if(!session_->send(m,frame_)){fault_=true;frame_.clear();return nullptr;}
  return &frame_;
 }
 // A failed/busy/expired attempt consumes its nonce, not a logical chunk.
 // A new prepare reseals the same message with a fresh sequence.
 bool complete(bool sent){
  if(frame_.empty()||waiting_||fault_)return false;
  frame_.clear();if(!sent)return true;
  if(!sender_.transmitted()){fault_=true;return false;}
  waiting_=query_;return true;
 }
 bool receive(const Bytes &packet){
  if(!session_||!waiting_||fault_)return false;
  OtaMessage m;if(!session_->receive(packet,m))return false;return accept_authenticated(*session_,m);
 }
 // Only called by the local authenticated RX route.
 bool accept_authenticated(OtaSecureFrame &session,const OtaMessage &m){
  if(session_!=&session||!waiting_||fault_||!sender_.accept(m))return false;
  waiting_=false;return true;
 }
 void timeout(){if(waiting_){sender_.timeout();waiting_=false;}}
 bool waiting()const{return waiting_;}bool done()const{return sender_.done();}bool failed()const{return fault_||sender_.failed();}
 uint32_t committed()const{return sender_.committed();}
 private:std::shared_ptr<const FirmwareBundle> bundle_;OtaSecureFrame *session_=nullptr;PackedSendEndpoint sender_;Bytes frame_;bool query_=false,waiting_=false,fault_=false;
};
}
