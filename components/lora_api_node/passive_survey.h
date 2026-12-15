#pragma once
#include "esphome/components/lora_api_wire/channel_radio.h"
#include "esphome/core/hal.h"
#include "../lora_survey_core/survey_core.h"
#include <driver/gpio.h>
#include <esp_timer.h>
namespace esphome::lora_api_node {
// Single short receive-only sweep, using the existing legacy SPI client.
// Async driver ownership cannot yet be acquired safely; never access its SPI.
enum class PassiveResult { Complete, Busy, Failed, RestoreFailed };
inline PassiveResult passive_sweep(sx126x::SX126x *radio,int busy,int dio,const lora_api_wire::Phy &phy,std::array<uint8_t,40> &out){
#if LAP_NATIVE_ASYNC
 (void)radio;(void)busy;(void)dio;(void)phy;(void)out;return PassiveResult::Busy;
#else
 if(busy<0||dio<0||!lora_api_wire::radio_idle(radio)||gpio_get_level(gpio_num_t(busy))||gpio_get_level(gpio_num_t(dio)))return PassiveResult::Busy;
 const auto deadline=esp_timer_get_time()+500000;
 auto ready=[&](bool bounded=true){const auto until=esp_timer_get_time()+30000;while(gpio_get_level(gpio_num_t(busy))){if(esp_timer_get_time()>=until||(bounded&&esp_timer_get_time()>=deadline))return false;delayMicroseconds(10);}return !bounded||esp_timer_get_time()<deadline;};
 auto write=[&](std::initializer_list<uint8_t> b){if(!ready())return false;radio->enable();for(auto v:b)radio->transfer_byte(v);radio->disable();delayMicroseconds(2);return ready();};
 auto read=[&](uint8_t op,uint8_t &v,bool bounded=true){if(!ready(bounded))return false;radio->enable();radio->transfer_byte(op);auto status=radio->transfer_byte(0);v=radio->transfer_byte(0);radio->disable();auto cmd=(status>>1)&7;const auto mode=status&0x70;return cmd!=3&&cmd!=4&&cmd!=5&&(mode==0x50||(op==0x11&&(mode==0x20||mode==0x30)));};
 // GFSK 58.6 kHz, same fixed receive-only setup as the gateway monitor.
 bool ok=write({0x80,0})&&write({0x08,0,0,0,0,0,0,0,0})&&write({0x02,0xff,0xff})&&write({0x80,1})&&write({0x8a,0})&&write({0x8b,0x00,0xc8,0x00,0x00,0x0c,0x00,0x14,0x7b})&&write({0x8c,0x00,0x20,0x00,0x00,0x00,0x00,0xff,0x01,0x00});
 uint8_t initial_type=255;ok=ok&&read(0x11,initial_type)&&initial_type==0;
 std::array<uint8_t,40> result{};std::vector<uint8_t> readings;readings.reserve(8);
 for(size_t i=0;ok&&i<lora_api_wire::OPERATING_CHANNELS.size();++i){auto f=lora_survey::pll_word(lora_api_wire::OPERATING_CHANNELS[i]);ok=write({0x80,1})&&write({0x02,0xff,0xff})&&write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff});if(!ok)break;
  delayMicroseconds(2000);readings.clear();for(unsigned j=0;j<8;++j){uint8_t v=0;if(!read(0x15,v)){ok=false;break;}readings.push_back(v);delayMicroseconds(2000);}if(!ok)break;
  auto b=lora_survey::summarize(readings,190);result[i*4]=b.mean;result[i*4+1]=b.peak;result[i*4+2]=b.floor;result[i*4+3]=b.occupancy;
 }
 // Always restore, even after the first setup command fails. No TX on a failed restore.
 uint8_t raw=0,type=0;
 if(!ready(false)||!lora_api_wire::tune_phy(radio,phy)||!read(0x11,type,false)||type!=1||!read(0x15,raw,false))return PassiveResult::RestoreFailed;
 if(!ok)return PassiveResult::Failed;
 out=result;return PassiveResult::Complete;
#endif
}
}
