#pragma once
#include "durable_transport.h"
namespace esphome::lora_api_wire::ota {
// Candidate replacement for the existing shared ledger. ALL transmissions,
// including non-OTA, must pass through the same instance before deployment.
// Independent subband debt is conserved across reboot; laboratory uses a
// single global ledger so switching channels never multiplies its allowance.
enum class AirtimeMode { Normal, Fast, Laboratory };
class OtaAirtime {
 public:
 // Explicit opt-in high subband limit; only the project's qualified EU plan.
 // New ledgers conservatively start with a full rolling-window debt unless
 // the trusted local installer explicitly confirms a full idle window.
 bool restore_eu(uint32_t now,uint32_t ordinary_ms,uint32_t fast_high_ms,bool known_idle=false){
  ready_=false;lab_=false;
  if(!ordinary_ms||ordinary_ms>36000u||fast_high_ms<ordinary_ms||fast_high_ms>360000u)return false;
  normal_=ordinary_ms;low_.limit_ms=ordinary_ms;high_.limit_ms=fast_high_ms;
  ready_=low_.restore("lap_ota_lo",now,known_idle?0u:36000u)&&high_.restore("lap_ota_hi",now,known_idle?0u:360000u);return ready_;
 }
 bool restore_lab(uint32_t now,uint32_t ordinary_ms,bool explicitly_allowed,bool known_idle=false){
  ready_=false;lab_=true;if(!ordinary_ms||ordinary_ms>3600000u)return false;
  normal_=ordinary_ms;low_.limit_ms=ordinary_ms;
  ready_=low_.restore("lap_ota_lab",now,known_idle?0u:3600000u);low_.allow_lab_override(explicitly_allowed);return ready_;
 }
 bool override_lab(bool enabled,uint32_t now){return ready_&&lab_&&low_.set_override(enabled,now);}
 // Ordinary traffic gets priority and a 20% hard-ceiling reserve from OTA.
 // Normal OTA is additionally capped by the ordinary configured budget.
 // Passing ordinary_pending must reflect the actual transport queues.
 bool reserve(uint32_t now,const Phy &phy,size_t length,bool ota,AirtimeMode mode,bool ordinary_pending,const ChannelPlan &plan=ALL_CHANNELS){
  if(!ready_||!length||length>HEADER+CHUNK+TAG_SIZE)return false;
  if(ota&&ordinary_pending)return false;
  if(!phy.valid(plan))return false;
  if(!lab_&&(!plan.lab.empty()||!phy.valid()))return false;
  if(mode==AirtimeMode::Laboratory&&(!lab_||!low_.override_active(now)))return false;
  if(lab_&&mode==AirtimeMode::Fast)return false;
  if(!lab_&&ota&&mode==AirtimeMode::Fast&&phy.khz!=869525)return false;
  auto &ledger=!lab_&&phy.khz==869525?high_:low_;
  ledger.phy=phy;const auto hard=ledger.effective_limit(now);
  uint32_t cap=ota&&mode==AirtimeMode::Normal?std::min(normal_,hard):hard;
  // Do not permit a normal/fast request to accidentally use lab override.
  if(lab_&&mode!=AirtimeMode::Laboratory)cap=std::min(normal_,hard);
  if(ota)cap-=cap/5;
  return ledger.reserve_capped(now,length,cap);
 }
 void refresh(uint32_t now){if(ready_){low_.refresh(now);if(!lab_)high_.refresh(now);}}
 private:
 DurableAirtimeBudget low_,high_;uint32_t normal_=0;bool ready_=false,lab_=false;
};
}
