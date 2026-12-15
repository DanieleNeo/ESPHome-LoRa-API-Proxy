#pragma once
#include "link_quality.h"
#include <array>
namespace esphome::lora_api_gateway {
// Wrap-safe conservative bound shared by manual and adaptive migration.
inline bool migration_time_available(uint32_t now,uint32_t started,uint32_t lease,uint32_t reserve){
  return reserve<lease&&uint32_t(now-started)<lease-reserve;
}
// Additional acceptance gate for recommendation-driven migrations. The existing
// authenticated group transaction owns retuning, persistence and recovery.
struct AdaptiveNetworkTrial {
  static constexpr unsigned ROUNDS=2;
  static constexpr float RESERVE_DB=6.0f;
  bool active=false;
  unsigned rounds=0;
  uint16_t members=0;
  int gateway_power=LinkSurvey::UNKNOWN_POWER;
  std::array<int,8> node_power{};
  static bool known_power(int p){return p>=-3&&p<=22;}
  bool accept(unsigned slot,unsigned attempts,bool accepted,float rssi,float snr,float remote_rssi,float remote_snr,int gw,int node,unsigned sf)const{
    const float threshold=LinkQuality::typical_snr(sf);
    return active&&slot<node_power.size()&&(members&(1u<<slot))&&accepted&&attempts==1&&known_power(gw)&&known_power(node)&&gw==gateway_power&&node==node_power[slot]&&std::isfinite(rssi)&&std::isfinite(remote_rssi)&&std::isfinite(snr)&&std::isfinite(remote_snr)&&std::isfinite(threshold)&&std::min(snr,remote_snr)-threshold>=RESERVE_DB;
  }
};
}
