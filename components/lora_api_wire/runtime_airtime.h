#pragma once
#include "ota_airtime.h"
#include "radio_tx.h"
#include "discovery.h"
namespace esphome::lora_api_wire::ota {
// One atomic checkpoint covers the aggregate and both EU subbands. All TX
// paths use this instance. Legacy aggregate debt is seeded into BOTH bands
// once; non-EU/unknown PHY traffic is conservatively charged to both bands.
// No power-off time credit; no independent laboratory allowance per channel.
class RuntimeAirtime {
 public:
 Phy phy{};uint32_t limit_ms=36000,used=0;
 void set_eu(bool enabled){eu_=enabled;if(!enabled)fast_=0;sync();}
 bool restore(const char *ns,uint32_t now){
  ns_=ns;ready_=false;override_=false;uncertain_=false;nvs_handle_t h;
  if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK)return false;
  std::array<uint8_t,16> b{};size_t len=b.size();auto e=nvs_get_blob(h,"airtime_v2",b.data(),&len);
  std::array<uint32_t,3> debt{};
  if(e==ESP_ERR_NVS_NOT_FOUND){uint32_t old=0;e=nvs_get_u32(h,"airtime",&old);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;debt.fill(old);nvs_close(h);if(e!=ESP_OK||old>MAX||!checkpoint(debt))return false;}
  else {nvs_close(h);if(e!=ESP_OK||len!=b.size()||get32(b.data())!=MAGIC)return false;for(unsigned i=0;i<3;i++)debt[i]=get32(b.data()+4+4*i);}
  if(debt[0]>MAX||debt[1]>debt[0]||debt[2]>debt[0])return false;
  for(unsigned i=0;i<3;i++){ledgers_[i]={};if(debt[i]){ledgers_[i].entries[0]={now,now,debt[i]};ledgers_[i].count=1;ledgers_[i].used=debt[i];}}
  durable_=debt;last_refresh_=now;ready_=true;sync();return true;
 }
 bool ready()const{return ready_;}
 bool set_fast_limit(uint32_t cap){fast_=0;if(!cap)return true;if(!eu_||lab_allowed_||!limit_ms||limit_ms>36000u||cap<limit_ms||cap>360000u)return false;fast_=cap;return true;}
 bool fast_profile_allowed(const Phy &candidate,const ChannelPlan &plan)const{return eu_&&!lab_allowed_&&fast_&&limit_ms&&limit_ms<=36000u&&fast_>=limit_ms&&candidate.khz==869525&&candidate.valid()&&candidate.valid(plan)&&plan.lab.empty();}
 bool fast_allowed(const ChannelPlan &plan)const{return fast_profile_allowed(phy,plan);}
 void allow_lab_override(bool enabled){lab_allowed_=enabled;if(!enabled)override_=false;sync();}
 bool lab_allowed()const{return lab_allowed_;}
 bool override_active(uint32_t now){if(override_&&uint32_t(now-override_since_)>=1800000u)override_=false;sync();return override_;}
 bool set_override(bool enabled,uint32_t now){if(enabled&&(!lab_allowed_||!ready_))return false;override_=enabled;override_since_=now;sync();return true;}
 uint32_t effective_limit(uint32_t now){return override_active(now)?MAX:fast_allowed(ALL_CHANNELS)?fast_:limit_ms;}
 uint32_t telemetry_limit(uint32_t now){auto cap=effective_limit(now);return override_?cap:cap-cap/10;}
 void expire(uint32_t now){for(auto &l:ledgers_)l.expire(now);override_active(now);sync();}
 uint32_t remaining(uint32_t now){expire(now);auto cap=effective_limit(now);return used<cap?cap-used:0;}
 uint32_t wait_ms(uint32_t now,size_t length,bool telemetry=false){
  expire(now);auto cap=telemetry?telemetry_limit(now):effective_limit(now);auto cost=phy_airtime_ms(length,phy);if(cost>cap)return 3604000u;
  const auto &l=ledgers_[selected()];if(l.used<=cap-cost)return 0;uint32_t left=l.used;
  for(size_t i=0;i<l.count;i++){const auto &e=l.entries[(l.head+i)%l.entries.size()];left-=e.ms;if(left<=cap-cost)return 3604000u-uint32_t(now-e.last);}return 3604000u;
 }
 void refresh(uint32_t now){if(!ready_||uint32_t(now-last_refresh_)<60000u)return;last_refresh_=now;expire(now);auto next=ceilings(0,0);bool lower=false;for(unsigned i=0;i<3;i++)lower|=next[i]<durable_[i]&&(next[i]==0||durable_[i]-next[i]>=2000u);if(lower||uncertain_)checkpoint(next);}
 bool reserve(uint32_t now,size_t length,bool telemetry=false){return reserve_capped(now,length,telemetry?telemetry_limit(now):effective_limit(now));}
 bool reserve_ota(uint32_t now,size_t length,AirtimeMode mode,bool ordinary_pending,const ChannelPlan &plan){
  if(ordinary_pending||!length||length>HEADER+CHUNK+TAG_SIZE||!phy.valid(plan))return false;
  uint32_t cap=0;switch(mode){case AirtimeMode::Normal:cap=std::min(limit_ms,effective_limit(now));break;case AirtimeMode::Laboratory:if(!lab_allowed_||!override_active(now))return false;cap=effective_limit(now);break;case AirtimeMode::Fast:if(!fast_allowed(plan))return false;cap=effective_limit(now);break;default:return false;}return reserve_capped(now,length,cap-cap/5);
 }
 private:
 static constexpr uint32_t MAX=3600000u,MAGIC=0x4c415032u;
 std::array<AirtimeBudget,3> ledgers_{};std::array<uint32_t,3> durable_{};const char *ns_=nullptr;
 uint32_t fast_=0,last_refresh_=0,override_since_=0;bool eu_=true,ready_=false,lab_allowed_=false,override_=false,uncertain_=false;
 unsigned selected()const{return eu_&&!lab_allowed_&&!override_&&phy.valid()? (phy.khz==869525?2u:1u):0u;}
 void sync(){used=ledgers_[selected()].used;}
 std::array<uint32_t,3> ceilings(uint32_t cost,unsigned mask)const{std::array<uint32_t,3> out{};for(unsigned i=0;i<3;i++)out[i]=std::min<uint32_t>(MAX,((ledgers_[i].used+((mask&(1u<<i))?cost:0)+999u)/1000u)*1000u);out[0]=std::max(out[0],std::max(out[1],out[2]));return out;}
 bool checkpoint(const std::array<uint32_t,3> &next){Bytes b;put32(b,MAGIC);for(auto n:next)put32(b,n);nvs_handle_t h;if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK){uncertain_=true;return false;}auto e=nvs_set_blob(h,"airtime_v2",b.data(),b.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);if(e!=ESP_OK){uncertain_=true;return false;}durable_=next;uncertain_=false;return true;}
 bool reserve_capped(uint32_t now,size_t length,uint32_t ceiling){
  if(!ready_||!length||length>HEADER+CHUNK+TAG_SIZE||!phy.wire_valid())return false;
  expire(now);const auto cap=std::min(ceiling,effective_limit(now)),cost=phy_airtime_ms(length,phy);const auto sel=selected();
  if(cost>cap||used>cap-cost)return false;
  unsigned mask=sel?1u|(1u<<sel):7u;
  for(unsigned i=0;i<3;i++)if(mask&(1u<<i)){auto &l=ledgers_[i];if(cost>MAX||l.used>MAX-cost)return false;if(l.count==l.entries.size()&&uint32_t(now-l.entries[(l.head+l.count-1)%l.entries.size()].first)>=60000u)return false;}
  const auto next=ceilings(cost,mask);bool write=uncertain_;for(unsigned i=0;i<3;i++)write|=next[i]>durable_[i];if(write&&!checkpoint(next))return false;
  for(unsigned i=0;i<3;i++)if(mask&(1u<<i)){auto &l=ledgers_[i];l.phy=phy;if(!l.reserve_with_limit(now,length,MAX))return false;}
  sync();return true;
 }
};
enum class TxSlotState { Idle, Pending, Started, Completed, Expired, Invalidated, DriverRejected, DriverFailed };
// One prepared encrypted packet, scoped to the live association and PHY.
// Only a trusted local orchestrator holding exclusive OTA ownership may offer
// a packet. This is NOT a network authorization or a public OTA entry point.
// No packet is generated here and the production RX dispatch remains disabled.
class OtaTxSlot {
 public:
 static constexpr uint32_t TTL_MS=15000;
 bool offer(const Bytes &packet,const Association &a,const Phy &phy,bool gateway,AirtimeMode mode,uint32_t now){
  Header h;if(pending()||in_flight_||!a.valid||(mode==AirtimeMode::Fast&&(phy.khz!=869525||!phy.valid()))||!parse_header(packet,h)||h.version!=5||
    !(gateway?a.gateway_matches(h):a.node_matches(h)))return false;
  packet_=packet;request_=a.request;offer_=a.offer;phy_=phy;mode_=mode;at_=now;state_=TxSlotState::Pending;return true;
 }
 TxSlotState state()const{return state_;}
 bool pending()const{return state_==TxSlotState::Pending;}
 void invalidate(){if(pending())finish(TxSlotState::Invalidated);}
 void expire(uint32_t now){if(pending()&&uint32_t(now-at_)>=TTL_MS)finish(TxSlotState::Expired);}
 bool pump(uint32_t now,const Association &a,const Phy &phy,const ChannelPlan &plan,bool ordinary_pending,RuntimeAirtime &budget,RadioTx &tx,sx126x::SX126x *radio){
  expire(now);if(!pending())return false;
  if(!a.valid||!same_message(request_,a.request)||!same_message(offer_,a.offer)||phy!=phy_||budget.phy!=phy){invalidate();return false;}
  if(mode_==AirtimeMode::Fast&&!budget.fast_allowed(plan)){invalidate();return false;}
  if(ordinary_pending||!tx.ready(radio)||!budget.reserve_ota(now,packet_.size(),mode_,false,plan))return false;
  // Durable admission happens before the driver. A BUSY race retains debt,
  // and retires this packet rather than repeatedly charging on every loop.
  const bool started=tx.start(radio,packet_);
  if(started){state_=TxSlotState::Started;in_flight_=true;}else finish(TxSlotState::DriverRejected);
  return started;
 }
 // Keep the frame buffer alive until the asynchronous driver completes.
 void complete(int result){if(in_flight_){in_flight_=false;finish(result==0?TxSlotState::Completed:TxSlotState::DriverFailed);}}
 private:
 void finish(TxSlotState s){Bytes{}.swap(packet_);state_=s;}
 Bytes packet_;Header request_{},offer_{};Phy phy_{};AirtimeMode mode_=AirtimeMode::Normal;uint32_t at_=0;bool in_flight_=false;TxSlotState state_=TxSlotState::Idle;
};
}
