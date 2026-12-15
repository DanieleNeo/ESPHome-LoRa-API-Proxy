#pragma once
#include "control.h"
#include <nvs.h>
namespace esphome::lora_api_wire {
// Conservative reboot accounting without RTC or wall clock: restore the last
// durably reserved rolling-hour ceiling as debt at boot. Reserve in blocks to
// avoid a flash write for every frame. Power-off time is intentionally not credited.
class DurableAirtimeBudget : public AirtimeBudget {
 public:
  bool restore(const char *ns,uint32_t now,uint32_t missing_debt=0) {
    ns_=ns;ready_=false;override_=false;nvs_handle_t h;
    if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK)return false;
    uint32_t debt=0;auto e=nvs_get_u32(h,"airtime",&debt);nvs_close(h);
    if(e!=ESP_OK&&e!=ESP_ERR_NVS_NOT_FOUND)return false;
    if(missing_debt>3600000u)return false;
    if(e==ESP_ERR_NVS_NOT_FOUND&&missing_debt){debt=missing_debt;if(!checkpoint(debt))return false;}
    if(debt>3600000u)return false;
    head=count=used=0;entries={};durable_=debt;
    if(debt){entries[0]={now,now,debt};count=1;used=debt;}
    ready_=true;last_refresh_=now;return true;
  }
  // Expire only measured powered-on time. Persist a smaller ceiling at most
  // once per minute, including when traffic has stopped completely.
  void refresh(uint32_t now){
    if(!ready_||uint32_t(now-last_refresh_)<60000u)return;
    last_refresh_=now;expire(now);
    const uint32_t ceiling=((used+999u)/1000u)*1000u;
    if(ceiling<durable_&&(ceiling==0||durable_-ceiling>=2000u))checkpoint(ceiling);
  }
  // The override is volatile and expires automatically. It raises only the
  // scheduler ceiling, never clears the ledger or changes RF parameters.
  void allow_lab_override(bool enabled){lab_allowed_=enabled;if(!enabled)override_=false;}
  bool lab_allowed()const{return lab_allowed_;}
  bool override_active(uint32_t now){if(override_&&uint32_t(now-override_since_)>=1800000u)override_=false;return override_;}
  bool set_override(bool enabled,uint32_t now){if(enabled&&(!lab_allowed_||!ready_))return false;override_=enabled;override_since_=now;return true;}
  uint32_t effective_limit(uint32_t now){return override_active(now)?3600000u:high_band_active()?high_band_ms_:limit_ms;}
  uint32_t remaining(uint32_t now){expire(now);const auto cap=effective_limit(now);return used<cap?cap-used:0;}
  // Leave ten percent of the normal ceiling for association and control.
  // This is a soft partition inside the same hard rolling-hour budget.
  uint32_t telemetry_limit(uint32_t now){const auto cap=effective_limit(now);return override_active(now)?cap:cap-cap/10;}
  uint32_t wait_ms(uint32_t now,size_t length,bool telemetry=false){
    expire(now);const auto cap=telemetry?telemetry_limit(now):effective_limit(now);const auto cost=phy_airtime_ms(length,phy);
    if(cost>cap)return 3604000u;
    if(used<=cap-cost)return 0;
    uint32_t left=used;
    for(size_t i=0;i<count;++i){const auto &e=entries[(head+i)%entries.size()];left-=e.ms;if(left<=cap-cost)return 3604000u-uint32_t(now-e.last);}
    return 3604000u;
  }
  bool ready()const{return ready_;}
  bool reserve(uint32_t now,size_t length,bool telemetry=false) {
    return reserve_capped(now,length,telemetry?telemetry_limit(now):effective_limit(now));
  }
  // Shared ledger, optional lower scheduler ceiling; never raises hard cap.
  bool reserve_capped(uint32_t now,size_t length,uint32_t ceiling_limit){
    if(!ready_)return false;
    expire(now);const uint32_t cost=phy_airtime_ms(length,phy);
    const uint32_t cap=std::min(ceiling_limit,effective_limit(now));
    if(cost>cap||used>cap-cost)return false;
    const uint32_t need=used+cost;
    // Account for every frame even during override; the rounded checkpoint
    // must not be clamped to the *normal* limit when override is active.
    // uint32_t can be unsigned long on Xtensa, unlike the unsigned int literal.
    const uint32_t ceiling=std::min<uint32_t>(3600000u,((need+999u)/1000u)*1000u);
    if(need>durable_ || durable_>ceiling+2000u){if(!checkpoint(ceiling))return false;}
    return AirtimeBudget::reserve_with_limit(now,length,cap);
  }
 protected:
  // One aggregate rolling ledger. An explicitly configured high-band cap
  // applies only to the qualified 869525 kHz PHY. Low-band admissions still
  // count *all* prior airtime; this deliberately overcounts across subbands.
  bool configure_high_band(uint32_t cap){
    high_band_ms_=0;
    if(!cap)return true;
    if(lab_allowed_||!limit_ms||limit_ms>36000u||cap<limit_ms||cap>360000u)return false;
    high_band_ms_=cap;return true;
  }
  bool high_band_active()const{return high_band_ms_&&limit_ms&&limit_ms<=36000u&&high_band_ms_>=limit_ms&&!lab_allowed_&&phy.khz==869525&&phy.valid();}
 private:
  uint32_t high_band_ms_=0;
  bool checkpoint(uint32_t ceiling){
    nvs_handle_t h;if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK)return false;
    auto e=nvs_set_u32(h,"airtime",ceiling);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
    if(e!=ESP_OK)return false;
    durable_=ceiling;return true;
  }
  const char *ns_=nullptr;uint32_t durable_=0,last_refresh_=0;bool ready_=false,lab_allowed_=false,override_=false;uint32_t override_since_=0;
};
// Per-slot durable membership and replay watermark. Commit authenticated, fully validated
// snapshots before publishing them. On reboot the same snapshot cannot restore
// stale state; the node will send a newer full descriptor after ACK timeout.
// Slot zero retains the legacy NVS key; other slots use independent keys.
class SnapshotWatermark {
 public:
  bool restore(unsigned slot=0) {
    if(slot>7)return false;
    key_=slot==0?"snapshot":"snapshot"+std::to_string(slot);
    ready_=false;bound_=false;retired_=false;nvs_handle_t h;
    if(nvs_open("lap_rx_guard",NVS_READWRITE,&h)!=ESP_OK)return false;
    std::array<uint8_t,14> b{};size_t len=b.size();auto e=nvs_get_blob(h,key_.c_str(),b.data(),&len);nvs_close(h);
    if(e==ESP_ERR_NVS_NOT_FOUND){ready_=true;return true;}
    if(e!=ESP_OK||len!=b.size())return false;
    std::copy_n(b.begin(),6,mac_.begin());boot_=get32(b.data()+6);seq_=get32(b.data()+10);
    if(!boot_){if(mac_!=Mac{}||seq_)return false;retired_=ready_=true;return true;}
    bound_=ready_=true;return true;
  }
  bool forget(){if(!ready_)return false;if(!store(Mac{},0,0))return false;bound_=false;retired_=true;return true;}
  bool retired() const{return retired_;}
  bool bound() const{return bound_;}
  const Mac &mac()const{return mac_;}
  bool matches(const Mac &m)const{return bound_&&mac_==m;}
  bool enroll(const Header &h){
    if(!can_pair(h))return false;
    if(bound_)return true;
    return store(h.mac,h.boot,0);
  }
  // Enrollment may renew the current boot, but never replace the durable MAC
  // or return to an earlier node boot epoch.
  bool can_pair(const Header &h) const {return ready_&&h.boot&&h.seq&&(!bound_||(h.mac==mac_&&h.boot>=boot_));}
  bool allows(const Header &h) const {
    return ready_&&h.boot&&h.seq&&(!bound_||(h.mac==mac_&&(h.boot>boot_||(h.boot==boot_&&h.seq>seq_))));
  }
  bool commit(const Header &h) {
    if(!allows(h))return false;
    return store(h.mac,h.boot,h.seq);
  }
 private:
  bool store(const Mac &mac,uint32_t boot,uint32_t seq){
    Bytes b(mac.begin(),mac.end());put32(b,boot);put32(b,seq);
    nvs_handle_t n;if(nvs_open("lap_rx_guard",NVS_READWRITE,&n)!=ESP_OK)return false;
    auto e=nvs_set_blob(n,key_.c_str(),b.data(),b.size());if(e==ESP_OK)e=nvs_commit(n);nvs_close(n);
    if(e!=ESP_OK)return false;
    mac_=mac;boot_=boot;seq_=seq;bound_=true;retired_=false;return true;
  }
  std::string key_="snapshot";
  Mac mac_{};uint32_t boot_=0,seq_=0;bool bound_=false,ready_=false,retired_=false;
};
}
