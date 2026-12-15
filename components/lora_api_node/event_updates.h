#pragma once
#include "../lora_api_wire/entity_schema.h"
namespace esphome::lora_api_node {
inline bool event_default(lora_api_wire::EntityKind kind) {
 const auto *schema=lora_api_wire::entity_schema(kind);return schema&&schema->event_default;
}
inline bool event_state_changed(const lora_api_wire::Field &previous,const lora_api_wire::Field &current) {
 return !lora_api_wire::entity_state_equal(previous,current,true);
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
