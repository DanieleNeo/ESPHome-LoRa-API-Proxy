#pragma once
#include "ota_boot.h"
namespace esphome::lora_api_wire::ota {
// Local lifecycle glue. Manager and Radio must outlive this object; call from
// a serialized device loop, including while discovery is incomplete. A trusted
// owner provides health checks, boot entropy, and the platform restart action.
// This does not assert ESPHome safe_mode exclusivity or enable bootloader rollback.
template<class Manager,class Radio> class DeviceBootLifecycle {
 public:
 DeviceBootLifecycle(Manager &manager,Radio &radio):manager_(manager),radio_(radio){}
 DeviceBootLifecycle(const DeviceBootLifecycle&)=delete;
 DeviceBootLifecycle& operator=(const DeviceBootLifecycle&)=delete;
 BootResult start(const Policy &policy,uint32_t now,uint64_t challenge){
  if(started_)return state_;
  started_=true;challenge_=challenge;state_=manager_.open(policy,now,challenge);
  if(state_==BootResult::AwaitingHealth&&!decode(manager_.journal().pending.data(),MANIFEST_SIZE,candidate_))state_=BootResult::Fault;
  return state_;
 }
 // Local action only, never implied by STAGED or a remote health response.
 // Restart is requested once, only after successful persistent selection.
 template<class Restart> bool activate(const Policy &policy,const SignedManifest &manifest,bool authorized,Restart restart){
  if(!authorized||!started_||restart_requested_||
     (state_!=BootResult::Stable&&state_!=BootResult::Confirmed&&state_!=BootResult::RolledBack)||!radio_.boot_activation_ready())return false;
  auto result=manager_.activate(policy,manifest);
  if(result==BootResult::Armed){state_=result;restart_requested_=true;restart();return true;}
  if(result==BootResult::Fault)state_=result;
  return false;
 }
 BootResult poll(uint32_t now,bool local_ok){
  if(state_!=BootResult::AwaitingHealth)return state_;
  // Enforce the boot deadline even without an association or with a busy radio.
  state_=manager_.tick(now,false,0);
  if(state_!=BootResult::AwaitingHealth){radio_.end_boot_health();return state_;}
  if(!radio_.boot_health_association())radio_.begin_boot_health(candidate_,challenge_);
  auto proof=radio_.poll_boot_health();
  const auto association=radio_.boot_health_association(); // independently validate live route
  if(proof.challenge&&association){state_=manager_.tick(now,local_ok,association,proof);}
  if(state_!=BootResult::AwaitingHealth)radio_.end_boot_health();
  return state_;
 }
 // Only expose a durable installed identity after a successful stable open,
 // confirmed boot, or reconciled rollback. No candidate or reachability proof.
 bool installed(SignedManifest &out)const{
  if(state_!=BootResult::Stable&&state_!=BootResult::Confirmed&&state_!=BootResult::RolledBack)return false;
  const auto &j=manager_.journal();if(j.phase!=BootPhase::Stable||!nonzero(j.installed))return false;out=j.installed;return true;
 }
 bool stable()const{return state_==BootResult::Stable||state_==BootResult::Confirmed||state_==BootResult::RolledBack;}
 uint64_t floor()const{return stable()?manager_.journal().floor:0;}
 bool check_staged(const Policy &p,const SignedManifest &m){return stable()&&manager_.check_staged(p,m);}
 BootResult state()const{return state_;}
 bool restart_requested()const{return restart_requested_;}
 private:
 Manager &manager_;Radio &radio_;Manifest candidate_{};BootResult state_=BootResult::Blocked;
 bool started_=false,restart_requested_=false;uint64_t challenge_=0;
};
}
