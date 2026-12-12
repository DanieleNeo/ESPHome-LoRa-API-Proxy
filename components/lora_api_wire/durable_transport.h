#pragma once
#include "control.h"
#include <nvs.h>
namespace esphome::lora_api_wire {
// Conservative reboot accounting without RTC or wall clock: restore the last
// durably reserved rolling-hour ceiling as debt at boot. Reserve in blocks to
// avoid a flash write for every frame. Power-off time is intentionally not credited.
class DurableAirtimeBudget : public AirtimeBudget {
 public:
  bool restore(const char *ns,uint32_t now) {
    ns_=ns;ready_=false;nvs_handle_t h;
    if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK)return false;
    uint32_t debt=0;auto e=nvs_get_u32(h,"airtime",&debt);nvs_close(h);
    if(e!=ESP_OK&&e!=ESP_ERR_NVS_NOT_FOUND)return false;
    if(debt>3600000u)return false;
    head=count=used=0;entries={};durable_=debt;
    if(debt){entries[0]={now,now,debt};count=1;used=debt;}
    ready_=true;return true;
  }
  bool reserve(uint32_t now,size_t length) {
    if(!ready_)return false;
    expire(now);const uint32_t cost=airtime_ms(length);
    if(cost>limit_ms||used>limit_ms-cost)return false;
    const uint32_t need=used+cost;
    // Never transmit before the durable ceiling includes this transmission.
    // A downward checkpoint is also safe once old airtime has expired.
    const uint32_t ceiling=std::min(limit_ms,((need+999u)/1000u)*1000u);
    if(need>durable_ || durable_>ceiling+2000u){
      nvs_handle_t h;if(nvs_open(ns_,NVS_READWRITE,&h)!=ESP_OK)return false;
      auto e=nvs_set_u32(h,"airtime",ceiling);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
      if(e!=ESP_OK)return false;
      durable_=ceiling;
    }
    return AirtimeBudget::reserve(now,length);
  }
 private:
  const char *ns_=nullptr;uint32_t durable_=0;bool ready_=false;
};
// One-node durable replay watermark. Commit authenticated, fully validated
// snapshots before publishing them. On reboot the same snapshot cannot restore
// stale state; the node will send a newer full descriptor after ACK timeout.
// This must become a per-node store when the multi-node registry is introduced.
class SnapshotWatermark {
 public:
  bool restore() {
    ready_=false;bound_=false;nvs_handle_t h;
    if(nvs_open("lap_rx_guard",NVS_READWRITE,&h)!=ESP_OK)return false;
    std::array<uint8_t,14> b{};size_t len=b.size();auto e=nvs_get_blob(h,"snapshot",b.data(),&len);nvs_close(h);
    if(e==ESP_ERR_NVS_NOT_FOUND){ready_=true;return true;}
    if(e!=ESP_OK||len!=b.size())return false;
    std::copy_n(b.begin(),6,mac_.begin());boot_=get32(b.data()+6);seq_=get32(b.data()+10);
    if(!boot_||!seq_)return false;
    bound_=ready_=true;return true;
  }
  // Enrollment may renew the current boot, but never replace the durable MAC
  // or return to an earlier node boot epoch.
  bool can_pair(const Header &h) const {return ready_&&(!bound_||(h.mac==mac_&&h.boot>=boot_));}
  bool allows(const Header &h) const {
    return ready_&&(!bound_||(h.mac==mac_&&(h.boot>boot_||(h.boot==boot_&&h.seq>seq_))));
  }
  bool commit(const Header &h) {
    if(!allows(h))return false;
    Bytes b(h.mac.begin(),h.mac.end());put32(b,h.boot);put32(b,h.seq);
    nvs_handle_t n;if(nvs_open("lap_rx_guard",NVS_READWRITE,&n)!=ESP_OK)return false;
    auto e=nvs_set_blob(n,"snapshot",b.data(),b.size());if(e==ESP_OK)e=nvs_commit(n);nvs_close(n);
    if(e!=ESP_OK)return false;
    mac_=h.mac;boot_=h.boot;seq_=h.seq;bound_=true;return true;
  }
 private:
  Mac mac_{};uint32_t boot_=0,seq_=0;bool bound_=false,ready_=false;
};
}
