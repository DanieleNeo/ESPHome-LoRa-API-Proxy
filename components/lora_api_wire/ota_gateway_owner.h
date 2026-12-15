#pragma once
#include "ota_fast_migration.h"
#include "ota_network_session.h"
namespace esphome::lora_api_wire::ota {
// Single serialized local gateway owner. Transport callbacks, policy, storage,
// and gateway must outlive it. No hardware/network setup here. The owner does
// not grant leases automatically, even on recovery. Caller must enforce
// exclusive gateway OTA/PHY access and a qualified persistent package store.
template<class Gateway,class JobStore,class FastStore,class Upload,class Open,class Crypto> class GatewayOtaOwner {
 using Supervisor=OtaSupervisor<JobStore,Gateway>;
 using Service=OtaService<Supervisor,Upload,Open,Crypto>;
 using Ingress=NetworkUploadIngress<Service>;
 public:
 GatewayOtaOwner(Gateway &gateway,JobStore &jobs,FastStore &fast,Upload &upload,Open open,Crypto &crypto)
 :supervisor_(jobs,gateway),service_(supervisor_,upload,std::move(open),crypto),ingress_(service_),session_(ingress_),fast_(fast,gateway){}
 GatewayOtaOwner(const GatewayOtaOwner&)=delete;GatewayOtaOwner& operator=(const GatewayOtaOwner&)=delete;
 bool recover(){if(session_.active()||service_.uploading()||state()==SupervisorState::Running)return false;bool job_ok=service_.recover();bool fast_ok=fast_.recover();ready_=job_ok&&fast_ok;return ready_;}
 void tick(uint32_t now){
  service_.tick(now);
  if((fast_.state()==FastState::Ready||fast_.state()==FastState::Entering)&&(state()==SupervisorState::Cancelled||state()==SupervisorState::Confirmed||state()==SupervisorState::Blocked))fast_.finish(now,true);
  fast_.poll(now,[this](){stop_radio();});
 }
 bool connect(uint64_t caller,uint32_t now,bool authenticated){return ready_&&session_.open(caller,now,authenticated);}
 template<class Read,class Write> bool poll_network(uint32_t now,const Policy &p,bool authorized,Read read,Write write){
  return session_.poll(now,p,ready_&&authorized,std::move(read),std::move(write));
 }
 void disconnect(){session_.close();}
 // Shutdown revokes all volatile permissions without inventing a durable
 // cancellation or forcing a unilateral FAST retune. Recovery is explicit.
 void quiesce(){ready_=false;disconnect();stop_radio();}
 bool prepare(const Policy &p,uint32_t size,const Digest &hash,AirtimeMode mode,bool authorized){
  return ready_&&fast_.state()==FastState::Idle&&mode!=AirtimeMode::Laboratory&&service_.prepare(p,size,hash,mode,authorized);
 }
 bool enter_fast(uint32_t now,uint32_t lease,bool authorized){
  return ready_&&state()==SupervisorState::Pending&&supervisor_.journal().mode==AirtimeMode::Fast&&!service_.uploading()&&fast_.begin(now,lease,authorized);
 }
 bool start(unsigned slot,const Policy &p,uint32_t now,bool authorized){return ready_&&route_allowed(now)&&service_.start(slot,p,authorized);}
 bool pause(bool authorized){return service_.pause(authorized);}
 bool cancel(bool authorized){return ready_&&service_.cancel(authorized);}
 bool finish_fast(uint32_t now,bool authorized){return fast_.finish(now,authorized);}
 template<class Ready> bool arm_activation(unsigned slot,const Policy &p,uint64_t nonce,uint32_t now,bool authorized,Ready probe){
  return ready_&&route_allowed(now)&&service_.arm_activation(slot,p,nonce,authorized,std::move(probe));
 }
 template<class Ready> bool arm_health(unsigned slot,const Policy &p,uint32_t now,bool authorized,Ready probe){
  return ready_&&route_allowed(now)&&service_.arm_health(slot,p,authorized,std::move(probe));
 }
 bool begin_reconcile(unsigned slot,const Policy &p,uint64_t nonce,uint32_t now,bool authorized){return ready_&&route_allowed(now)&&service_.begin_reconcile(slot,p,nonce,authorized);}
 bool poll_reconcile(const Policy &p,uint32_t now,bool authorized){return service_.poll_reconcile(p,ready_&&route_allowed(now)&&authorized);}
 // No policy switch during a session or live job. A recovered pending/staged
 // job may reselect its exact signed manifest policy for explicit recovery.
 bool can_select_policy(const Policy &p,Crypto &crypto)const{
  if(!ready_||session_.active()||service_.uploading()||supervisor_.local_operation_active()||fast_.state()!=FastState::Idle)return false;
  const auto s=state();
  if(s==SupervisorState::Empty||s==SupervisorState::Cancelled||s==SupervisorState::Confirmed)return p.enabled;
  if(s!=SupervisorState::Pending&&s!=SupervisorState::Staged)return false;
  Manifest m{};const auto &raw=supervisor_.journal().manifest;
  return authorize(raw.data(),raw.size(),p,crypto,m)==Result::Ok;
 }
 bool maintenance_idle()const{return ready_&&!session_.active()&&!service_.uploading()&&fast_.state()==FastState::Idle&&(state()==SupervisorState::Empty||state()==SupervisorState::Cancelled||state()==SupervisorState::Confirmed);}
 // Last durable authenticated installed report, only for the same target.
 // It is a historical hint, not proof of the current flash: the node still
 // validates the exact running image before accepting a delta plan.
 bool confirmed_base(const Policy &p,uint32_t &size,Digest &hash)const{
  const auto &raw=journal().manifest;Manifest m{};
  if(state()!=SupervisorState::Confirmed||!decode(raw.data(),raw.size(),m)||m.target!=p.target||std::string_view(m.board.data())!=p.board)return false;
  size=m.image_size;hash=m.image_sha256;return true;
 }
 const JobJournal &journal()const{return supervisor_.journal();}
 bool local_operation_active()const{return supervisor_.local_operation_active();}
 void release_local_operations(){supervisor_.end_reconcile();supervisor_.end_staged_health();}
 SupervisorState state()const{return service_.state();}
 FastState fast_state()const{return fast_.state();}
 private:
 bool route_allowed(uint32_t now)const{
  // After an expired FAST lease the job must be resumed with a fresh lease.
  // Reconciliation of a staged image can occur on the restored normal route.
  if(fast_.state()==FastState::Idle)return state()==SupervisorState::Staged||supervisor_.journal().mode==AirtimeMode::Normal;
  return supervisor_.journal().mode==AirtimeMode::Fast&&fast_.ready(now);
 }
 void stop_radio(){supervisor_.end_reconcile();supervisor_.end_staged_health();supervisor_.pause();}
 Supervisor supervisor_;Service service_;Ingress ingress_;NetworkUploadSession<Ingress> session_;FastMigration<FastStore,Gateway> fast_;bool ready_=false;
};
}
