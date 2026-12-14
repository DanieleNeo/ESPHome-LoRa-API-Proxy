#pragma once
#include "../lora_api_wire/wire.h"
namespace esphome::lora_api_node {
inline bool event_default(lora_api_wire::EntityKind kind) {
 using K=lora_api_wire::EntityKind;
 return kind==K::Binary||kind==K::Switch||kind==K::Number||kind==K::Select||kind==K::Light||kind==K::Cover;
}
inline bool event_state_changed(const lora_api_wire::Field &previous,const lora_api_wire::Field &current) {
 using K=lora_api_wire::EntityKind;
 if(previous.kind==K::Button)return false;
 if(previous.kind==K::Light)return previous.light_state!=current.light_state;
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
inline bool threshold_changed(const lora_api_wire::Field &a,const lora_api_wire::Field &b,float threshold){
 if(!std::isfinite(a.value)||!std::isfinite(b.value))return std::isfinite(a.value)!=std::isfinite(b.value);
 return std::abs(double(a.value)-double(b.value))>=threshold;
}
inline bool valid_gps(float lat,float lon){return std::isfinite(lat)&&std::isfinite(lon)&&std::abs(lat)<=90&&std::abs(lon)<=180;}
inline double gps_distance_m(float a,float b,float c,float d){
 constexpr double rad=3.14159265358979323846/180.0;
 double x=std::sin((double(c)-a)*rad/2),y=std::sin((double(d)-b)*rad/2);
 double h=x*x+std::cos(a*rad)*std::cos(c*rad)*y*y;
 return 12742000.0*std::asin(std::sqrt(std::clamp(h,0.0,1.0)));
}
inline bool gps_changed(float a,float b,float c,float d,float threshold){
 bool old=valid_gps(a,b),now=valid_gps(c,d);
 return old!=now||(old&&gps_distance_m(a,b,c,d)>=threshold);
}
inline bool event_due(uint32_t now,uint32_t last_snapshot,uint32_t last_poll,uint32_t minimum_ms){
 return uint32_t(now-last_snapshot)>=minimum_ms&&uint32_t(now-last_poll)>=250u;
}
}
