#pragma once
#include "channel.h"
#include "radio_tx.h"
namespace esphome::lora_api_wire {
// Do not retune from a packet callback. Both backends keep the requested
// frequency across subsequent configure() calls (e.g. power changes).
inline bool tune_channel(sx126x::SX126x *radio,uint32_t khz){
 if(!operating_channel(khz)||!radio_idle(radio))return false;
 radio->set_frequency(khz*1000u);radio->configure();return radio->is_ready()&&!radio->is_failed();
}
}
