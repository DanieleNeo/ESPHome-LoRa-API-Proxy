#pragma once
#include "ota_send_runtime.h"
#include "ota_rx_route.h"
#include "runtime_airtime.h"
namespace esphome::lora_api_wire::ota {
enum class LocalJobState { Idle, Running, Verified, Paused, Failed };
// One local, explicitly authorized sender. The owning gateway supplies the
// existing scheduler slot, including its terminal driver state. No new radio
// counter, persistent job store, automatic arming or remote commands here.
class LocalPackedJob {
 public:
 static constexpr uint32_t RESPONSE_MS=15000, INTERFRAME_MS=250;
 template<class Crypto> bool begin(LocalOtaRxRoute::SessionHandle session,std::shared_ptr<const FirmwareBundle> bundle,Crypto &crypto,uint32_t base_size,const Digest &base_hash){
  if(running()||!session||!bundle)return false;
  auto sender=std::unique_ptr<PackedSendRuntime>(new(std::nothrow) PackedSendRuntime());
  if(!sender||!sender->arm_bundle(*session,std::move(bundle),crypto,base_size,base_hash))return false;
  session_=std::move(session);sender_=std::move(sender);state_=LocalJobState::Running;committed_=0;offered_=false;errors_=0;gap_=false;return true;
 }
 bool running()const{return state_==LocalJobState::Running;}
 LocalJobState state()const{return state_;}
 uint32_t committed()const{return committed_;}
 void pause(){if(running())finish(LocalJobState::Paused);}
 void observe(uint32_t now,TxSlotState slot){
  if(!running()||!offered_||slot==TxSlotState::Pending||slot==TxSlotState::Started)return;
  offered_=false;gap_=true;last_terminal_=now;const bool sent=slot==TxSlotState::Completed;
  if(!sender_->complete(sent)){finish(LocalJobState::Failed);return;}
  if(sent){errors_=0;if(sender_->waiting())query_at_=now;}
  else if(slot!=TxSlotState::Expired&&++errors_>=8){finish(LocalJobState::Failed);return;}
 }
 template<class Offer> void pump(uint32_t now,TxSlotState slot,Offer offer){
  observe(now,slot);if(!running())return;
  if(sender_->waiting()&&uint32_t(now-query_at_)>=RESPONSE_MS)sender_->timeout();
  if(sender_->done()||sender_->failed()){finish(sender_->done()?LocalJobState::Verified:LocalJobState::Failed);return;}
  if((gap_&&uint32_t(now-last_terminal_)<INTERFRAME_MS)||offered_||slot==TxSlotState::Pending||slot==TxSlotState::Started||sender_->waiting())return;
  const auto *frame=sender_->prepare();if(!frame){if(sender_->failed())finish(LocalJobState::Failed);return;}
  if(offer(*frame))offered_=true;
 }
 void receive(OtaSecureFrame &session,const OtaMessage &m,uint32_t now,TxSlotState slot){
  observe(now,slot);if(!running()||session_.get()!=&session)return;
  if(!sender_->accept_authenticated(session,m))return;
  committed_=sender_->committed();if(sender_->done()||sender_->failed())finish(sender_->done()?LocalJobState::Verified:LocalJobState::Failed);
 }
 private:
 void finish(LocalJobState state){if(sender_)committed_=sender_->committed();sender_.reset();session_.reset();offered_=false;state_=state;}
 LocalOtaRxRoute::SessionHandle session_;std::unique_ptr<PackedSendRuntime> sender_;LocalJobState state_=LocalJobState::Idle;
 uint32_t committed_=0,query_at_=0,last_terminal_=0;unsigned errors_=0;bool offered_=false,gap_=false;
};
}
