#pragma once
#include "ota_transfer.h"
#include "ota_ownership.h"
namespace esphome::lora_api_wire::ota {
using SignedManifest=std::array<uint8_t,MANIFEST_SIZE>;
// One atomic journal: previous trusted release is retained until IDF confirms
// the candidate. Approved is persisted BEFORE marking valid, allowing recovery
// from a reset between bootloader commit and journal finalization.
enum class BootPhase:uint8_t { Stable=0, Armed=1, Approved=2 };
struct BootJournal { BootPhase phase=BootPhase::Stable;uint32_t stable=0,candidate=0;uint64_t floor=0;SignedManifest installed{},pending{}; };
using BootRecord=std::array<uint8_t,412>;
inline BootRecord encode_boot(const BootJournal &j){
 BootRecord r{};r[0]='L';r[1]='A';r[2]='B';r[3]='1';r[4]=uint8_t(j.phase);put_u32(r.data()+8,j.stable);put_u32(r.data()+12,j.candidate);
 for(unsigned i=0;i<8;++i)r[16+i]=uint8_t(j.floor>>(8*i));
 std::copy(j.installed.begin(),j.installed.end(),r.begin()+24);std::copy(j.pending.begin(),j.pending.end(),r.begin()+216);
 put_u32(r.data()+408,checkpoint_crc(r.data(),408));return r;
}
inline bool decode_boot(const BootRecord &r,BootJournal &out){
 if(r[0]!='L'||r[1]!='A'||r[2]!='B'||r[3]!='1'||r[4]>2||r[5]||r[6]||r[7]||read_le(r.data()+408,4)!=checkpoint_crc(r.data(),408))return false;
 BootJournal j{};j.phase=BootPhase(r[4]);j.stable=uint32_t(read_le(r.data()+8,4));j.candidate=uint32_t(read_le(r.data()+12,4));j.floor=read_le(r.data()+16,8);
 std::copy_n(r.begin()+24,MANIFEST_SIZE,j.installed.begin());std::copy_n(r.begin()+216,MANIFEST_SIZE,j.pending.begin());Manifest m{};
 if(!j.stable||!j.floor||(nonzero(j.installed)&&(!decode(j.installed.data(),j.installed.size(),m)||m.release!=j.floor)))return false;
 if(j.phase==BootPhase::Stable){if(j.candidate||nonzero(j.pending))return false;}
 else if(!j.candidate||j.candidate==j.stable||!decode(j.pending.data(),j.pending.size(),m)||m.release<=j.floor)return false;
 out=j;return true;
}
enum class ImageState { Confirmed, Pending, Other };
enum class BootResult { Stable, Missing, Blocked, Armed, AwaitingHealth, Confirmed, RolledBack, RollbackRequested, Rejected, Fault };
// Local-only proof. The caller must mint a fresh unpredictable challenge per
// boot, and deliver this event ONLY after individually authenticated, replay-
// checked, challenge-correlated gateway response on the current association.
// No raw packet parser or public API can supply this proof here.
struct BootProof { uint64_t challenge=0,association=0; };
// Backend: load/save atomic BootRecord, running/selected/next addresses,
// capacity(addr), state(addr), hash(addr,len,out), staged(manifest,crypto),
// retire_stage(journal,crypto) (idempotent cleanup of consumed checkpoint),
// select(addr), confirm(), rollback(), rollback_ready(), exclusive_policy().
// exclusive_policy is a trusted integration assertion: no other flash writers
// or automatic boot confirmation, bootloader rollback enabled and tested.
// Hold shared Boot lease across activation or validation. After reset reopen.
template<class Backend,class Crypto> class BootManager {
 public:
 static constexpr uint32_t HEALTH_MS=180000;
 BootManager(Backend &b,Crypto &c,OtaOwnership &o):b_(b),c_(c),owner_(o){}
 BootResult open(const Policy &policy,uint32_t now,uint64_t challenge){
  if(waiting_)return BootResult::AwaitingHealth; // cannot extend deadline by reopening
  close();if(!policy.enabled||!b_.exclusive_policy())return BootResult::Blocked;
  lease_=owner_.acquire(OtaOwnership::Kind::Boot);if(!lease_)return BootResult::Blocked;
  BootRecord r{};auto l=b_.load(r);if(l==LoadCheckpoint::Missing)return finish(BootResult::Missing);
  if(l!=LoadCheckpoint::Present||!decode_boot(r,j_)||j_.floor<policy.installed_release)return fault();
  if(nonzero(j_.installed)&&!signed_identity(j_.installed,j_.floor-1,j_.stable,policy))return fault();
  const auto running=b_.running(),selected=b_.selected();
  if(j_.phase==BootPhase::Stable){if(running!=j_.stable||selected!=running||b_.state(running)!=ImageState::Confirmed||(nonzero(j_.installed)&&!verify_hash(j_.installed,running)))return fault();return finish(BootResult::Stable);}
  if(running==j_.stable){
   if(b_.state(running)!=ImageState::Confirmed||(nonzero(j_.installed)&&!verify_hash(j_.installed,running)))return fault();
   if(selected==j_.candidate)return finish(BootResult::Armed);
   if(selected!=running)return fault();
   clear_pending();return persist()?finish(BootResult::RolledBack):fault();
  }
  if(running!=j_.candidate||selected!=running)return fault();
  const auto state=b_.state(running);
  if(!signed_identity(j_.pending,j_.floor,running,policy)||!verify_hash(j_.pending,running))return state==ImageState::Pending?reject():fault();
  if(state==ImageState::Confirmed){if(j_.phase!=BootPhase::Approved)return fault();return finalize();}
  if(state!=ImageState::Pending||!challenge||!b_.rollback_ready())return state==ImageState::Pending?reject():fault();
  started_=now;challenge_=challenge;waiting_=true;return BootResult::AwaitingHealth;
 }
 // Local provisioning only; never recreate a missing floor on ordinary boot.
 BootResult provision(const Policy &p,uint64_t floor,const SignedManifest &installed={}){
  if(waiting_)return BootResult::Blocked;
  close();if(!p.enabled||!floor||floor<p.installed_release||!b_.exclusive_policy())return BootResult::Blocked;
  lease_=owner_.acquire(OtaOwnership::Kind::Boot);if(!lease_)return BootResult::Blocked;
  BootRecord r{};if(b_.load(r)!=LoadCheckpoint::Missing)return fault();
  const auto running=b_.running();if(!running||b_.selected()!=running||b_.state(running)!=ImageState::Confirmed)return fault();
  if(nonzero(installed)&&(!signed_identity(installed,floor-1,running,p,floor)||!verify_hash(installed,running)))return fault();
  j_={};j_.stable=running;j_.floor=floor;j_.installed=installed;return persist()?finish(BootResult::Stable):fault();
 }
 BootResult activate(const Policy &p,const SignedManifest &m){
  if(waiting_)return BootResult::Blocked;
  close();if(!p.enabled||!b_.exclusive_policy())return BootResult::Blocked;
  lease_=owner_.acquire(OtaOwnership::Kind::Boot);if(!lease_)return BootResult::Blocked;
  BootRecord r{};if(b_.load(r)!=LoadCheckpoint::Present||!decode_boot(r,j_))return fault();
  const auto running=b_.running(),target=b_.next();
  if(j_.phase!=BootPhase::Stable||running!=j_.stable||b_.selected()!=running||b_.state(running)!=ImageState::Confirmed||!target||target==running)return finish(BootResult::Rejected);
  if(j_.floor<p.installed_release||(nonzero(j_.installed)&&(!signed_identity(j_.installed,j_.floor-1,running,p,j_.floor)||!verify_hash(j_.installed,running)))||!signed_identity(m,j_.floor,target,p)||!b_.staged(m,c_)||!verify_hash(m,target))return finish(BootResult::Rejected);
  j_.phase=BootPhase::Armed;j_.candidate=target;j_.pending=m;
  if(!persist())return fault(); // never select before durable intent
  if(!b_.select(target))return fault(); // ambiguous result: reconcile on reopen
  return finish(BootResult::Armed);
 }
 BootResult tick(uint32_t now,bool local_ok,uint64_t current_association,const BootProof &proof={}){
  if(!waiting_)return BootResult::Blocked;
  if(b_.running()!=j_.candidate||b_.selected()!=j_.candidate||b_.state(j_.candidate)!=ImageState::Pending)return fault();
  if(!b_.exclusive_policy()||uint32_t(now-started_)>=HEALTH_MS)return reject();
  if(!local_ok||!current_association||proof.challenge!=challenge_||proof.association!=current_association)return BootResult::AwaitingHealth;
  j_.phase=BootPhase::Approved;if(!persist())return fault();
  if(!b_.confirm())return fault(); // never advance floor on ambiguous call
  if(b_.state(j_.candidate)!=ImageState::Confirmed)return fault();
  return finalize();
 }
 // Read-only revalidation before recovering an activation permit. A stale
 // receipt never suffices; the exact staged bytes and durable floor must agree.
 bool check_staged(const Policy &p,const SignedManifest &m){
  if(waiting_||!p.enabled||!b_.exclusive_policy())return false;
  auto lease=owner_.acquire(OtaOwnership::Kind::Boot);if(!lease)return false;
  BootRecord r{};BootJournal j{};const auto run=b_.running(),target=b_.next();
  return b_.load(r)==LoadCheckpoint::Present&&decode_boot(r,j)&&j.phase==BootPhase::Stable&&j.floor>=p.installed_release&&j.stable==run&&b_.selected()==run&&b_.state(run)==ImageState::Confirmed&&target&&target!=run&&(!nonzero(j.installed)||(signed_identity(j.installed,j.floor-1,run,p,j.floor)&&verify_hash(j.installed,run)))&&signed_identity(m,j.floor,target,p)&&b_.staged(m,c_)&&verify_hash(m,target);
 }
 const BootJournal &journal()const{return j_;}
 private:
 bool signed_identity(const SignedManifest &s,uint64_t floor,uint32_t addr,const Policy &p,uint64_t exact=0){
  auto policy=p;policy.installed_release=floor;policy.inactive_capacity=b_.capacity(addr);Manifest m{};
  return authorize(s.data(),s.size(),policy,c_,m)==Result::Ok&&(!exact||m.release==exact);
 }
 bool verify_hash(const SignedManifest &s,uint32_t addr){Manifest m{};Digest d{};return decode(s.data(),s.size(),m)&&b_.hash(addr,m.image_size,d)&&d==m.image_sha256;}
 bool persist(){return b_.save(encode_boot(j_));}
 void clear_pending(){j_.phase=BootPhase::Stable;j_.candidate=0;j_.pending={};}
 BootResult finalize(){Manifest m{};if(!decode(j_.pending.data(),j_.pending.size(),m)||!b_.retire_stage(j_,c_))return fault();j_.stable=j_.candidate;j_.floor=m.release;j_.installed=j_.pending;clear_pending();return persist()?finish(BootResult::Confirmed):fault();}
 BootResult reject(){waiting_=false;const bool ok=b_.rollback();return finish(ok?BootResult::RollbackRequested:BootResult::Fault);}
 BootResult fault(){return finish(BootResult::Fault);}
 BootResult finish(BootResult r){close();return r;}
 void close(){waiting_=false;challenge_=0;lease_.reset();}
 Backend &b_;Crypto &c_;OtaOwnership &owner_;OtaOwnership::Lease lease_{};BootJournal j_{};bool waiting_=false;uint32_t started_=0;uint64_t challenge_=0;
};
}
