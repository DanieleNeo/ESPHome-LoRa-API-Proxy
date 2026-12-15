#pragma once
#include <cstdint>
namespace esphome::lora_api_wire {
struct PowerTrial {
 static constexpr uint32_t LEASE_MS=180000, COOLDOWN_MS=300000;
 bool active=false, used=false; int8_t baseline=0; uint32_t started=0;
 bool eligible(uint32_t now,int current,int target,int cap) const {
  return !active&&(!used||uint32_t(now-started)>=COOLDOWN_MS)&&target>=-3&&target<=cap&&current<=cap&&current-target>=1&&current-target<=2;
 }
 void begin(uint32_t now,int8_t power){active=used=true;baseline=power;started=now;}
 bool expired(uint32_t now) const {return active&&uint32_t(now-started)>=LEASE_MS;}
 void finish(){active=false;}
};
}
