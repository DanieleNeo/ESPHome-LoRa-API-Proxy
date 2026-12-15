#pragma once
#include "ota_supervisor.h"
namespace esphome::lora_api_wire::ota {
// Transport-neutral, serialized local service. A trusted endpoint must bind
// Caller to a unique authenticated connection (never a client-provided ID),
// resolve current Policy itself and call disconnect/tick. No socket, ISR or
// ESPHome VFS assumptions. Fixed server-owned package path, no client paths.
// Upload and source adapters implement the existing POSIX contracts.
template<class Supervisor,class Upload,class Open,class Crypto> class OtaService {
 public:
 using Caller=uint64_t;
 static constexpr uint32_t UPLOAD_IDLE_MS=30000, UPLOAD_MAX_MS=600000;
 static constexpr size_t MAX_APPEND=4096;
 OtaService(Supervisor &s,Upload &u,Open open,Crypto &crypto):supervisor_(s),upload_(u),open_(std::move(open)),crypto_(crypto){}
 OtaService(const OtaService&)=delete;OtaService& operator=(const OtaService&)=delete;
 ~OtaService(){abort_upload();}
 bool recover(){if(caller_)return false;return supervisor_.recover();}
 bool begin_upload(Caller caller,size_t size,uint32_t now,bool authorized){
  if(!caller||!authorized||caller_||!replaceable()||!upload_.begin(size,true))return false;
  caller_=caller;started_=last_=now;return true;
 }
 bool append(Caller caller,size_t offset,const uint8_t *p,size_t n,uint32_t now,bool authorized){
  tick(now);if(!caller||caller!=caller_)return false;
  if(!authorized||!p||!n||n>MAX_APPEND||!upload_.append(offset,p,n)){abort_upload();return false;}
  last_=now;return true;
 }
 bool finish_upload(Caller caller,const Policy &policy,uint32_t now,bool authorized){
  tick(now);if(!caller||caller!=caller_)return false;
  if(!authorized||!replaceable()){abort_upload();return false;}
  bool ok=upload_.finish(policy,crypto_);abort_upload();return ok;
 }
 void disconnect(Caller caller){if(caller&&caller==caller_)abort_upload();}
 void tick(uint32_t now){if(caller_&&(uint32_t(now-last_)>=UPLOAD_IDLE_MS||uint32_t(now-started_)>=UPLOAD_MAX_MS))abort_upload();supervisor_.poll();}
 bool prepare(const Policy &p,uint32_t base_size,const Digest &base,AirtimeMode mode,bool authorized){
  return authorized&&!caller_&&replaceable()&&supervisor_.prepare(open_(p,crypto_),p,crypto_,base_size,base,mode,true);
 }
 bool start(unsigned slot,const Policy &p,bool authorized){return authorized&&!caller_&&supervisor_.start(slot,open_(p,crypto_),p,crypto_,true);}
 bool pause(bool authorized){if(!authorized||supervisor_.state()!=SupervisorState::Running)return false;supervisor_.pause();return true;}
 bool cancel(bool authorized){return authorized&&!caller_&&supervisor_.cancel(true);}
 template<class Ready> bool arm_health(unsigned slot,const Policy &p,bool authorized,Ready ready){return authorized&&!caller_&&supervisor_.arm_staged_health(slot,p,crypto_,true,std::move(ready));}
 template<class Ready> bool arm_activation(unsigned slot,const Policy &p,uint64_t nonce,bool authorized,Ready ready){return authorized&&!caller_&&supervisor_.arm_remote_activation(slot,p,crypto_,nonce,true,std::move(ready));}
 bool begin_reconcile(unsigned slot,const Policy &p,uint64_t nonce,bool authorized){return authorized&&!caller_&&supervisor_.begin_reconcile(slot,p,crypto_,nonce,true);}
 bool poll_reconcile(const Policy &p,bool authorized){return supervisor_.poll_reconcile(p,crypto_,authorized);}
 void end_reconcile(bool authorized){if(authorized)supervisor_.end_reconcile();}
 bool uploading()const{return caller_!=0;}
 SupervisorState state()const{return supervisor_.state();}
 private:
 bool replaceable()const{auto s=state();return s==SupervisorState::Empty||s==SupervisorState::Cancelled||s==SupervisorState::Confirmed;}
 void abort_upload(){if(caller_){upload_.abort();caller_=0;}}
 Supervisor &supervisor_;Upload &upload_;Open open_;Crypto &crypto_;Caller caller_=0;uint32_t started_=0,last_=0;
};
}
