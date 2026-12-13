#pragma once
#include "../lora_api_wire/wire.h"
namespace esphome::lora_api_node {
inline bool event_default(lora_api_wire::EntityKind kind) {
 using K=lora_api_wire::EntityKind;
 return kind==K::Binary||kind==K::Switch||kind==K::Number;
}
inline bool event_state_changed(const lora_api_wire::Field &previous,const lora_api_wire::Field &current) {
 using K=lora_api_wire::EntityKind;
 if(previous.kind==K::Button)return false;
 if(previous.kind==K::Text)return previous.text_valid!=current.text_valid||(previous.text_valid&&previous.text!=current.text);
 bool a=std::isfinite(previous.value),b=std::isfinite(current.value);
 if(a!=b)return true;
 if(!a)return false;
 if(previous.kind==K::Numeric){
  const double scale=std::pow(10.0,previous.decimals);
  return std::round(double(previous.value)*scale)!=std::round(double(current.value)*scale);
 }
 return previous.value!=current.value;
}
inline bool event_due(uint32_t now,uint32_t last_snapshot,uint32_t last_poll,uint32_t minimum_ms){
 return uint32_t(now-last_snapshot)>=minimum_ms&&uint32_t(now-last_poll)>=250u;
}
}
