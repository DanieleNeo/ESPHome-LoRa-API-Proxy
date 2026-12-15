#pragma once
#include "ota_device_boot.h"
#include "ota_stage_receipt.h"
#include "ota_installed.h"
#include "ota_airtime.h"
#include <functional>
#include <memory>
namespace esphome::lora_api_wire::ota {
// Local device owner. Platform must supply real exclusive boot/flash policy,
// trusted key, entropy, health and restart. No radio message can grant a lease.
// This object, its collaborators and callbacks must outlive the radio loop.
// A receive lease is explicit, bounded and never persisted across resets.
template<class Lifecycle,class Radio,class Stage,class Crypto,class Store> class DeviceOtaManager {
 public:
 static constexpr uint32_t MAX_RECEIVE_MS=7u*24*60*60*1000, REPORT_MS=120000;
 DeviceOtaManager(Lifecycle &life,Radio &radio,std::shared_ptr<Stage> stage,Crypto &crypto,Store &store,std::function<void()> restart):life_(life),radio_(radio),stage_(std::move(stage)),crypto_(crypto),store_(store),restart_(std::move(restart)){}
 DeviceOtaManager(const DeviceOtaManager&)=delete;DeviceOtaManager& operator=(const DeviceOtaManager&)=delete;
 BootResult start(const Policy &policy,uint32_t now,uint64_t challenge){
  if(started_)return life_.state();
  if(!policy.enabled||policy.board.empty()||policy.board.size()>=board_.size()||!stage_||!restart_)return BootResult::Blocked;
  started_=true;std::copy(policy.board.begin(),policy.board.end(),board_.begin());policy_=policy;policy_.board=std::string_view(board_.data(),policy.board.size());
  auto state=life_.start(policy_,now,challenge);report_from_=now;report_=life_.stable();return state;
 }
 bool authorize_receive(uint32_t now,uint32_t duration,AirtimeMode mode,bool activate){
  if(!started_||!life_.stable()||receiving_||recovering_||!duration||duration>MAX_RECEIVE_MS)return false;
  radio_.end_installed_report();report_=false;receiving_=true;verified_=false;fault_=false;allow_activation_=activate;start_=now;duration_=duration;mode_=mode;return true;
 }
 // Local consent after reset/expiry. No automatic reuse of an old permit.
 bool authorize_recovery(uint32_t now){
  if(!started_||!life_.stable()||receiving_||recovering_)return false;
  radio_.end_installed_report();report_=false;StageReceipt r{};SignedManifest m{};auto p=current_policy();
  if(store_.load(r)!=LoadCheckpoint::Present||!decode_stage_receipt(r,m)||!life_.check_staged(p,m))return false;
  manifest_=m;verified_=true;fault_=false;recovering_=true;recovery_armed_=false;start_=now;duration_=60000;return true;
 }
 void stop(){receiving_=recovering_=recovery_armed_=report_=false;radio_.end_packed_ota();radio_.end_remote_activation();radio_.end_installed_report();}
 void tick(uint32_t now,bool local_ok){
  if(!started_)return;
  auto previous=life_.state();auto state=life_.poll(now,local_ok);
  if(state==BootResult::Confirmed&&previous!=state){report_=true;report_from_=now;}
  if(!life_.stable()){stop();return;}
  if((receiving_||recovering_)&&uint32_t(now-start_)>=duration_){stop();return;}
  if(receiving_){
   if(radio_.packed_ota_active())return;
   if(verified_||fault_){receiving_=false;return;}
   auto p=current_policy();
   std::function<void()> action;if(allow_activation_)action=[this](){activate();};
   radio_.begin_packed_ota(stage_,p,mode_,[this](const SignedManifest &m,BootHealthIdentity &i){return verified(m,i);},std::move(action));return;
  }
  if(recovering_){
   if(radio_.remote_activation_active())return;
   if(recovery_armed_){recovering_=false;recovery_armed_=false;return;}
   BootHealthIdentity i{};if(!installed_identity(manifest_,crypto_,i)){recovering_=false;fault_=true;return;}
   recovery_armed_=radio_.arm_remote_activation(i,[this](){activate();});return;
  }
  if(report_&&uint32_t(now-report_from_)<REPORT_MS&&!radio_.installed_report_active()){
   SignedManifest m{};BootHealthIdentity i{};if(life_.installed(m)&&installed_identity(m,crypto_,i))radio_.arm_installed_report(i);
  }else if(report_&&uint32_t(now-report_from_)>=REPORT_MS){radio_.end_installed_report();report_=false;}
 }
 bool verified()const{return verified_;}bool fault()const{return fault_;}
 private:
 Policy current_policy()const{auto p=policy_;p.installed_release=std::max(p.installed_release,life_.floor());return p;}
 bool verified(const SignedManifest &m,BootHealthIdentity &i){
  if(!receiving_||fault_||!installed_identity(m,crypto_,i))return false;
  if(verified_)return manifest_==m;
  const auto r=encode_stage_receipt(m);StageReceipt old{};
  if(!(store_.load(old)==LoadCheckpoint::Present&&old==r)&&!store_.save(r)){fault_=true;return false;}
  manifest_=m;verified_=true;return true;
 }
 void activate(){
  if((!receiving_&&!recovering_)||!verified_||fault_)return;
  receiving_=recovering_=recovery_armed_=false;
  if(!life_.activate(current_policy(),manifest_,true,restart_))fault_=true;
 }
 Lifecycle &life_;Radio &radio_;std::shared_ptr<Stage> stage_;Crypto &crypto_;Store &store_;std::function<void()> restart_;
 Policy policy_{};std::array<char,32> board_{};SignedManifest manifest_{};AirtimeMode mode_=AirtimeMode::Normal;
 uint32_t start_=0,duration_=0,report_from_=0;bool started_=false,receiving_=false,recovering_=false,recovery_armed_=false,allow_activation_=false,verified_=false,fault_=false,report_=false;
};
}
