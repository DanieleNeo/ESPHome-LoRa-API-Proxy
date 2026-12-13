#pragma once
#include "channel.h"
#include "radio_tx.h"
namespace esphome::lora_api_wire {
// Do not retune from a packet callback. Both backends keep the requested
// frequency across subsequent configure() calls (e.g. power changes).
inline bool tune_phy(sx126x::SX126x *radio,const Phy &p){
 if(!p.wire_valid()||!radio_idle(radio))return false;
 static constexpr sx126x::SX126xBw widths[]={sx126x::SX126X_BW_7810,sx126x::SX126X_BW_10420,sx126x::SX126X_BW_15630,sx126x::SX126X_BW_20830,sx126x::SX126X_BW_31250,sx126x::SX126X_BW_41670,sx126x::SX126X_BW_62500,sx126x::SX126X_BW_125000,sx126x::SX126X_BW_250000,sx126x::SX126X_BW_500000};
 radio->set_frequency(p.khz*1000u);radio->set_bandwidth(widths[bw_index(p.bw)]);
 radio->set_spreading_factor(p.sf);radio->set_coding_rate(p.cr-4);radio->set_preamble_size(p.preamble);
 radio->configure();return radio->is_ready()&&!radio->is_failed();
}
inline bool tune_channel(sx126x::SX126x *radio,uint32_t khz){
 if(!operating_channel(khz)||!radio_idle(radio))return false;
 radio->set_frequency(khz*1000u);radio->configure();return radio->is_ready()&&!radio->is_failed();
}
}
