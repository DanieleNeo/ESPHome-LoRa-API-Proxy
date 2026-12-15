#pragma once
#include "ota_supervisor.h"
namespace esphome::lora_api_wire::ota {
// Return intent is durable BEFORE the existing unanimous network migration.
// A reset never grants a fresh lease or resumes OTA; explicitly recover to the
// original PHY. No blind local retune, no change to the shared airtime ledger.
using FastRecord=std::array<uint8_t,16>;
struct FastIntent {Phy origin{},target{};bool pending=false;};
inline FastRecord encode_fast(const FastIntent &i){FastRecord r{};r[0]='L';r[1]='A';r[2]='F';r[3]='1';if(i.pending){put_u32(r.data()+4,phy_code(i.origin));put_u32(r.data()+8,phy_code(i.target));}put_u32(r.data()+12,checkpoint_crc(r.data(),12));return r;}
inline bool decode_fast(const FastRecord &r,FastIntent &i){
 if(r[0]!='L'||r[1]!='A'||r[2]!='F'||r[3]!='1'||read_le(r.data()+12,4)!=checkpoint_crc(r.data(),12))return false;
 auto a=uint32_t(read_le(r.data()+4,4)),b=uint32_t(read_le(r.data()+8,4));FastIntent x{};
 if(a||b){if(!decode_phy(a,x.origin)||!decode_phy(b,x.target)||!x.origin.valid()||!x.target.valid()||x.origin.khz==869525||x.target.khz!=869525)return false;auto p=x.origin;p.khz=869525;if(p!=x.target)return false;x.pending=true;}i=x;return true;
}
enum class FastState {Idle, Entering, Ready, Returning, Recovery, Blocked};
// Gateway must serialize this owner with other local PHY/job operations.
// poll() returns to origin on expiry or finish, only via request_profile.
// stop_job() must pause the local sender and release its route. Caller must
// also release activation/boot-health ownership before returning. No forced
// retune if members are offline; retain the durable recovery intent instead.
template<class Store,class Gateway> class FastMigration {
 public:
 static constexpr uint32_t MAX_LEASE_MS=7u*24*60*60*1000, RETRY_MS=10000;
 FastMigration(Store &s,Gateway &g):store_(s),gateway_(g){}
 FastMigration(const FastMigration&)=delete;FastMigration& operator=(const FastMigration&)=delete;
 bool recover(){if(state_==FastState::Entering||state_==FastState::Ready||state_==FastState::Returning||gateway_.migrating())return false;FastRecord r{};auto l=store_.load(r);if(l==JobLoad::Missing){intent_={};state_=FastState::Idle;return true;}if(l!=JobLoad::Present||!decode_fast(r,intent_)){state_=FastState::Blocked;return false;}state_=intent_.pending?FastState::Recovery:FastState::Idle;return true;}
 bool begin(uint32_t now,uint32_t lease,bool authorized){
  if(!authorized||state_!=FastState::Idle||!lease||lease>MAX_LEASE_MS||gateway_.migrating()||!gateway_.ota_migration_ready())return false;
  FastIntent i{};i.origin=gateway_.active_phy();i.target=i.origin;i.target.khz=869525;i.pending=true;
  if(i.origin.khz==869525||!i.origin.valid()||!gateway_.fast_profile_eligible(i.target))return false;
  if(!save(i))return false;
  started_=now;lease_=lease;last_=now;state_=FastState::Entering;
  if(!gateway_.request_profile(i.target)){state_=FastState::Recovery;return false;}return true;
 }
 bool finish(uint32_t now,bool authorized){if(!authorized||(state_!=FastState::Ready&&state_!=FastState::Entering&&state_!=FastState::Recovery))return false;state_=FastState::Returning;last_=now-RETRY_MS;return true;}
 template<class Stop> void poll(uint32_t now,Stop stop_job){
  if(state_==FastState::Entering){if(uint32_t(now-started_)>=lease_){state_=FastState::Returning;last_=now-RETRY_MS;}else if(!gateway_.migrating()){
    if(gateway_.active_phy()==intent_.target&&gateway_.ota_migration_ready()&&gateway_.fast_profile_eligible(intent_.target)&&gateway_.ota_migration_verified())state_=FastState::Ready;
    else if(gateway_.active_phy()!=intent_.target||!gateway_.ota_migration_verified()) {state_=FastState::Returning;last_=now-RETRY_MS;}
   }}
  if(state_==FastState::Ready&&(uint32_t(now-started_)>=lease_||gateway_.active_phy()!=intent_.target||!gateway_.fast_profile_eligible(intent_.target))){state_=FastState::Returning;last_=now-RETRY_MS;}
  if(state_!=FastState::Returning)return;
  stop_job();if(gateway_.migrating()||!gateway_.ota_migration_ready())return;
  if(gateway_.active_phy()==intent_.origin){if(save(FastIntent{}))state_=FastState::Idle;return;}
  if(gateway_.active_phy()!=intent_.target){state_=FastState::Recovery;return;}
  if(uint32_t(now-last_)>=RETRY_MS){last_=now;gateway_.request_profile(intent_.origin);}
 }
 bool ready(uint32_t now)const{return uint32_t(now-started_)<lease_&&state_==FastState::Ready&&gateway_.active_phy()==intent_.target&&!gateway_.migrating()&&gateway_.fast_profile_eligible(intent_.target);}
 FastState state()const{return state_;}
 private:
 bool save(const FastIntent &i){if(!store_.save(encode_fast(i))){state_=FastState::Blocked;return false;}intent_=i;return true;}
 Store &store_;Gateway &gateway_;FastIntent intent_{};FastState state_=FastState::Blocked;uint32_t started_=0,lease_=0,last_=0;
};
}
