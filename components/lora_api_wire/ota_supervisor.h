#pragma once
#include "ota_local_job.h"
#include "ota_installed.h"
namespace esphome::lora_api_wire::ota {
// Persist authorization intent, never a radio nonce, slot, or presumed progress.
// A recovered job must be explicitly reauthorized and bind a fresh live route.
enum class JobPhase:uint8_t { Pending=1, Staged=2, Cancelled=3, Confirmed=4 };
struct JobJournal {
 JobPhase phase=JobPhase::Pending;
 std::array<uint8_t,MANIFEST_SIZE> manifest{};
 uint32_t base_size=0; Digest base_hash{}; AirtimeMode mode=AirtimeMode::Normal;
};
using JobRecord=std::array<uint8_t,240>;
inline JobRecord encode_job(const JobJournal &j){
 JobRecord r{};r[0]='L';r[1]='A';r[2]='J';r[3]='1';r[4]=uint8_t(j.phase);r[5]=uint8_t(j.mode);
 std::copy(j.manifest.begin(),j.manifest.end(),r.begin()+8);put_u32(r.data()+200,j.base_size);
 std::copy(j.base_hash.begin(),j.base_hash.end(),r.begin()+204);put_u32(r.data()+236,checkpoint_crc(r.data(),236));return r;
}
inline bool decode_job(const JobRecord &r,JobJournal &j){
 if(r[0]!='L'||r[1]!='A'||r[2]!='J'||r[3]!='1'||r[4]<1||r[4]>4||r[5]>2||r[6]||r[7]||read_le(r.data()+236,4)!=checkpoint_crc(r.data(),236))return false;
 JobJournal x{};x.phase=JobPhase(r[4]);x.mode=AirtimeMode(r[5]);std::copy_n(r.begin()+8,MANIFEST_SIZE,x.manifest.begin());x.base_size=uint32_t(read_le(r.data()+200,4));std::copy_n(r.begin()+204,32,x.base_hash.begin());
 Manifest m{};if(!decode(x.manifest.data(),x.manifest.size(),m)||bool(x.base_size)!=nonzero(x.base_hash))return false;j=x;return true;
}
enum class JobLoad { Missing, Present, Error };
enum class SupervisorState { Empty, Pending, Running, Staged, Cancelled, Blocked, Confirmed };
// Store implements load(JobRecord&), save(JobRecord); Gateway is the existing
// local packed owner API. Only a trusted, serialized local caller may use this
// supervisor; the caller must exclusively own the gateway job/boot-health APIs.
// Staged is a transfer observation, NOT authorization to activate or reboot.
template<class Store,class Gateway> class OtaSupervisor {
 public:
 OtaSupervisor(Store &store,Gateway &gateway):store_(store),gateway_(gateway){}
 OtaSupervisor(const OtaSupervisor&)=delete;OtaSupervisor& operator=(const OtaSupervisor&)=delete;
 bool recover(){
  if(state_==SupervisorState::Running)return false;
  end_reconcile();end_staged_health();
  JobRecord r{};auto loaded=store_.load(r);
  if(loaded==JobLoad::Missing){state_=SupervisorState::Empty;return true;}
  if(loaded!=JobLoad::Present||!decode_job(r,journal_)){state_=SupervisorState::Blocked;return false;}
  state_=journal_.phase==JobPhase::Pending?SupervisorState::Pending:journal_.phase==JobPhase::Staged?SupervisorState::Staged:journal_.phase==JobPhase::Confirmed?SupervisorState::Confirmed:SupervisorState::Cancelled;return true;
 }
 template<class Crypto> bool prepare(std::shared_ptr<const FirmwareBundle> bundle,const Policy &policy,Crypto &crypto,uint32_t base_size,const Digest &base,AirtimeMode mode,bool locally_authorized){
  if(!locally_authorized||(state_!=SupervisorState::Empty&&state_!=SupervisorState::Cancelled&&state_!=SupervisorState::Confirmed)||!bundle||bool(base_size)!=nonzero(base)||unsigned(mode)>2)return false;
  Manifest m{};if(authorize(bundle->manifest().data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok)return false;
  JobJournal next{};next.manifest=bundle->manifest();next.base_size=base_size;next.base_hash=base;next.mode=mode;return persist(next,SupervisorState::Pending);
 }
 template<class Crypto> bool start(unsigned slot,std::shared_ptr<const FirmwareBundle> bundle,const Policy &policy,Crypto &crypto,bool locally_authorized){
  if(!locally_authorized||state_!=SupervisorState::Pending||!bundle||bundle->manifest()!=journal_.manifest)return false;
  Manifest m{};if(authorize(journal_.manifest.data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok)return false;
  if(!gateway_.begin_packed_ota(slot,std::move(bundle),crypto,journal_.base_size,journal_.base_hash,journal_.mode))return false;
  state_=SupervisorState::Running;return true;
 }
 void poll(){
  if(state_!=SupervisorState::Running)return;
  auto s=gateway_.packed_ota_state();if(s==LocalJobState::Running)return;
  Manifest m{};bool verified=s==LocalJobState::Verified&&decode(journal_.manifest.data(),MANIFEST_SIZE,m)&&gateway_.packed_ota_committed()==m.image_size;
  gateway_.end_packed_ota();
  if(!verified){state_=SupervisorState::Pending;return;}
  auto next=journal_;next.phase=JobPhase::Staged;persist(next,SupervisorState::Staged);
 }
 void pause(){if(state_==SupervisorState::Running){gateway_.end_packed_ota();state_=SupervisorState::Pending;}}
 bool cancel(bool locally_authorized){
  if(!locally_authorized||(state_!=SupervisorState::Running&&state_!=SupervisorState::Pending&&state_!=SupervisorState::Staged))return false;
  end_reconcile();end_staged_health();pause();auto next=journal_;next.phase=JobPhase::Cancelled;return persist(next,SupervisorState::Cancelled);
 }
 // Bind boot health only to the exact durable STAGED manifest and current policy.
 // Gateway rebinds within a fixed local authorization window after reassociation.
 template<class Crypto,class Ready> bool arm_staged_health(unsigned slot,const Policy &policy,Crypto &crypto,bool locally_authorized,Ready ready){
  if(!locally_authorized||state_!=SupervisorState::Staged)return false;
  Manifest m{};if(authorize(journal_.manifest.data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok)return false;
  end_reconcile();end_staged_health();
  if(!gateway_.request_boot_health(slot,m,std::move(ready)))return false;
  health_cleanup_=[this](){gateway_.end_boot_health();};return true;
 }
 template<class Crypto,class Ready> bool arm_remote_activation(unsigned slot,const Policy &policy,Crypto &crypto,uint64_t nonce,bool authorized,Ready ready){
  if(!authorized||state_!=SupervisorState::Staged||!nonce)return false;
  Manifest m{};BootHealthIdentity identity{};
  if(authorize(journal_.manifest.data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok||!installed_identity(journal_.manifest,crypto,identity))return false;
  end_reconcile();end_staged_health();
  if(!gateway_.request_remote_activation(slot,m,identity,nonce,std::move(ready)))return false;
  health_cleanup_=[this](){gateway_.end_boot_health();};return true;
 }
 void end_staged_health(){if(health_cleanup_){auto cleanup=std::move(health_cleanup_);health_cleanup_={};cleanup();}}
 ~OtaSupervisor(){end_reconcile();end_staged_health();pause();}
 // Explicit, current-policy query for the exact durable signed manifest.
 // Do not infer confirmation from STAGED, a health response or a restart.
 template<class Crypto> bool begin_reconcile(unsigned slot,const Policy &policy,Crypto &crypto,uint64_t nonce,bool locally_authorized){
  if(!locally_authorized||state_!=SupervisorState::Staged||!nonce||reconcile_cleanup_)return false;
  Manifest m{};BootHealthIdentity identity{};
  if(authorize(journal_.manifest.data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok||!installed_identity(journal_.manifest,crypto,identity))return false;
  end_staged_health();if(!gateway_.request_installed(slot,m,identity,nonce))return false;
  reconcile_identity_=identity;reconcile_cleanup_=[this](){gateway_.end_installed();};return true;
 }
 // Local caller must poll with the current authorization; proof is consumed
 // once, and an ambiguous commit blocks until durable journal reread.
 template<class Crypto> bool poll_reconcile(const Policy &policy,Crypto &crypto,bool locally_authorized){
  if(state_!=SupervisorState::Staged||!reconcile_cleanup_)return false;
  Manifest m{};BootHealthIdentity identity{};
  if(!locally_authorized||authorize(journal_.manifest.data(),MANIFEST_SIZE,policy,crypto,m)!=Result::Ok||!installed_identity(journal_.manifest,crypto,identity)||!(identity==reconcile_identity_)){end_reconcile();return false;}
  if(!gateway_.consume_installed(identity)){if(!gateway_.installed_query_active())end_reconcile();return false;}
  end_reconcile();auto next=journal_;next.phase=JobPhase::Confirmed;return persist(next,SupervisorState::Confirmed);
 }
 void end_reconcile(){if(reconcile_cleanup_){auto cleanup=std::move(reconcile_cleanup_);reconcile_cleanup_={};cleanup();}}
 bool local_operation_active()const{return bool(health_cleanup_)||bool(reconcile_cleanup_);}
 SupervisorState state()const{return state_;}
 const JobJournal &journal()const{return journal_;}
 private:
 bool persist(const JobJournal &j,SupervisorState state){if(!store_.save(encode_job(j))){state_=SupervisorState::Blocked;return false;}journal_=j;state_=state;return true;}
 BootHealthIdentity reconcile_identity_{};std::function<void()> reconcile_cleanup_,health_cleanup_;
 Store &store_;Gateway &gateway_;JobJournal journal_{};SupervisorState state_=SupervisorState::Blocked;
};
}
