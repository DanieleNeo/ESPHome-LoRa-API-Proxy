#pragma once
#include "control.h"
namespace esphome::lora_api_wire {
// Non-cryptographic, independent per peer, epoch, sequence and purpose.
inline uint32_t traffic_hash(const Mac &mac,uint32_t epoch,uint32_t seq,uint32_t salt){
 uint32_t h=2166136261u;for(auto v:mac)h=(h^v)*16777619u;
 h=(h^epoch)*16777619u;h=(h^seq)*16777619u;h=(h^salt)*16777619u;
 h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;return h^(h>>16);
}
// Add at most 5 s or 5% of the nominal period. Do not change ACK deadlines,
// discovery/migration timing or urgent explicit snapshots.
inline uint32_t telemetry_spacing(uint32_t period_ms,const Mac &mac,uint32_t epoch,uint32_t seq){
 const auto spread=std::min<uint32_t>(5000u,period_ms/20u);
 return period_ms+traffic_hash(mac,epoch,seq,0x71u)%(spread+1u);
}
inline uint32_t snapshot_retry_spacing(const Mac &mac,uint32_t epoch,uint32_t seq,unsigned attempt,const Phy &phy,size_t bytes){
 const auto window=std::max<uint32_t>(250u,std::min<uint32_t>(2000u,phy_airtime_ms(bytes,phy)));
 return traffic_hash(mac,epoch,seq,0x7200u+attempt)%(window+1u);
}
// Advance only after a real transmission, never on an idle loop iteration.
inline unsigned peer_after(unsigned served,unsigned count){return count?(served+1u)%count:0;}
}
