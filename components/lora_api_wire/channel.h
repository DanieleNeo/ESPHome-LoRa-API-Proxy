#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
namespace esphome::lora_api_wire {
// RC1 qualifies frequency migration only. PHY and the single conservative
// rolling-hour budget are unchanged; these channels all accommodate BW125.
constexpr uint32_t BOOTSTRAP_KHZ=868300;
constexpr std::array<uint32_t,10> OPERATING_CHANNELS={868100,868150,868200,868250,868300,868350,868400,868450,868500,869525};
inline bool operating_channel(uint32_t f){for(auto c:OPERATING_CHANNELS)if(c==f)return true;return false;}
constexpr uint16_t ALL_CHANNELS=(1u<<OPERATING_CHANNELS.size())-1u;
constexpr uint16_t BOOTSTRAP_ONLY=1u<<4;
inline bool channel_allowed(uint32_t f,uint16_t mask){for(size_t i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==f)return (mask&(1u<<i))!=0;return false;}
inline uint32_t next_scan_channel(uint32_t f,uint16_t mask){
 size_t start=0;for(size_t i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==f){start=i;break;}
 for(size_t n=1;n<=OPERATING_CHANNELS.size();++n){auto c=OPERATING_CHANNELS[(start+n)%OPERATING_CHANNELS.size()];if(channel_allowed(c,mask))return c;}
 return 0;
}
constexpr uint32_t MIGRATION_TRIAL_MS=30000;
inline bool deadline_reached(uint32_t now,uint32_t deadline){return int32_t(now-deadline)>=0;}
}
