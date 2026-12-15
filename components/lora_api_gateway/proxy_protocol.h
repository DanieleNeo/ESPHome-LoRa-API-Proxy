#pragma once
#include <cstdint>
#include <cmath>
#include <limits>
#include <cstring>
#include <string>
#include <vector>
#include <utility>
#include <set>
#include "../lora_api_wire/control.h"

namespace esphome::lora_api_gateway::protocol {
using Bytes = std::vector<uint8_t>;
struct Message { uint16_t type; Bytes data; };
using Messages = std::vector<Message>;
// Minimal protobuf encoder for the native ESPHome messages supported by this proxy.
// Field numbers must match ESPHome API definitions; unsupported entity types are not advertised.
inline void varint(Bytes &b, uint64_t v) {
  while (v >= 128) { b.push_back(uint8_t(v & 127) | 128); v >>= 7; }
  b.push_back(uint8_t(v));
}
inline void uint_field(Bytes &b, unsigned f, uint64_t v) { varint(b, f * 8); varint(b, v); }
inline void fixed_field(Bytes &b, unsigned f, uint32_t v) {
  varint(b, f * 8 + 5); for (int i=0;i<4;i++) b.push_back(uint8_t(v >> (8*i)));
}
inline void float_field(Bytes &b, unsigned f, float v) { uint32_t bits; static_assert(sizeof(v)==sizeof(bits)); std::memcpy(&bits,&v,4); fixed_field(b,f,bits); }
inline void str_field(Bytes &b, unsigned f, const std::string &v) { varint(b,f*8+2); varint(b,v.size()); b.insert(b.end(),v.begin(),v.end()); }
inline bool read_varint(const Bytes &b, size_t &p, uint64_t &v) {
  v=0; for (unsigned i=0;i<10;i++) { if(p>=b.size()) return false; uint8_t c=b[p++]; if(i==9 && c>1) return false; v|=uint64_t(c&127)<<(7*i); if(!(c&128)) return true; } return false;
}
// ESPHome Noise wire envelope: indicator + big endian length.
inline void be16(Bytes &b, uint16_t v) { b.push_back(v>>8); b.push_back(v&255); }
inline uint16_t get16(const uint8_t *b) { return uint16_t(b[0])<<8 | b[1]; }
inline Bytes envelope(const Bytes &b) { Bytes r; r.reserve(b.size()+3);r.push_back(1);be16(r,uint16_t(b.size()));r.insert(r.end(),b.begin(),b.end());return r; }
inline Bytes inner(const Message &m) { Bytes b;be16(b,m.type);be16(b,uint16_t(m.data.size()));b.insert(b.end(),m.data.begin(),m.data.end());return b; }
inline bool decode_inner(const Bytes &b, Message &m) { if(b.size()<4||get16(b.data()+2)!=b.size()-4)return false;m.type=get16(b.data());m.data.assign(b.begin()+4,b.end());return true; }
inline Bytes prologue(const Bytes &hello) { const std::string s="NoiseAPIInit";Bytes b(s.begin(),s.end());be16(b,uint16_t(hello.size()));b.insert(b.end(),hello.begin(),hello.end());return b; }
inline Bytes server_hello(const std::string &name, const std::string &mac_compact) { Bytes b{1};b.insert(b.end(),name.begin(),name.end());b.push_back(0);b.insert(b.end(),mac_compact.begin(),mac_compact.end());b.push_back(0);return b; }

// A registry independent of the radio backend; entity IDs and keys are stable.
inline uint32_t entity_key(const std::string &id) {
  uint32_t hash=2166136261u; for(unsigned char c:id) {hash^=c;hash*=16777619u;} return hash;
}
// cached values retain their own expiry and dirty bit; invalid values are sent as missing state.
struct Entity {
  std::string id,name,unit,device_class,icon;
  uint8_t category=0,state_class=1;
  uint32_t key=0, last_rx=0, timeout_ms=900000;
  unsigned decimals=0; bool received=false, dirty=false, diagnostic=false;
  float value=std::numeric_limits<float>::quiet_NaN();
  lora_api_wire::EntityKind kind=lora_api_wire::EntityKind::Numeric;std::string text;bool text_valid=false;
  float minimum=0,maximum=0,step=0;
  std::vector<std::string> options;
  uint8_t cover_traits=0, actuator_traits=0;uint16_t fan_speed_count=0;
  uint8_t climate_modes=0,climate_flags=0,climate_unit=0;float climate_current_step=0.1f;std::array<uint8_t,14> climate_state{255};
  std::vector<uint8_t> light_modes;std::array<uint8_t,12> light_state{};
  bool valid() const { return received && (kind==lora_api_wire::EntityKind::Text?text_valid:std::isfinite(value)); }
  void receive_text(const std::string &v,bool valid_text,uint32_t now){bool old=valid();dirty=dirty||old!=valid_text||(valid_text&&text!=v);received=true;text_valid=valid_text;text=v;last_rx=now;}
  void receive(float v,uint32_t now) {
    bool old_valid=valid(); float old=value; received=true;value=v;last_rx=now;
    dirty=dirty || old_valid!=valid() || (valid() && old!=v);
  }
  void expire(uint32_t now) {
    if(received && uint32_t(now-last_rx)>=timeout_ms) {dirty=dirty||valid();received=false;}
  }
};
// Derived diagnostic entities are appended only on the gateway; not sent over LoRa.
inline void append_link_diagnostics(std::vector<Entity> &out, std::set<uint32_t> &keys,bool downlink=false) {
  auto add=[&](const std::string &base,const char *name,const char *unit,const char *cls){
    Entity e;e.id=base;e.key=entity_key(e.id);unsigned suffix=1;
    while(!e.key||!keys.insert(e.key).second){e.id=base+"_"+std::to_string(suffix++);e.key=entity_key(e.id);}
    e.name=name;e.unit=unit;e.device_class=cls;e.decimals=1;e.timeout_ms=420000;e.diagnostic=true;
    out.push_back(std::move(e));
  };
  add("proxy_link_rssi","LoRa RSSI uplink","dBm","signal_strength");
  add("proxy_link_snr","LoRa SNR uplink","dB","");
  if(downlink){add("proxy_down_rssi","LoRa RSSI downlink","dBm","signal_strength");add("proxy_down_snr","LoRa SNR downlink","dB","");}
}
// Node availability is independent of the lifetime of a TCP connection.
struct Node {
  std::string name, friendly, mac, compact_mac;
  uint16_t port=0; bool online=false;
  std::vector<Entity> sensors;
  bool bidirectional=false, immediate=false; int8_t max_power=10; uint8_t hardware_max=10,radio_profile=0;
  Entity power, interval, command_rtt, airtime_used, airtime_limit, airtime_wait, airtime_override;
  bool airtime=false,lab_override_allowed=false;
  std::string command_status="Idle";bool command_dirty=false;
  bool survey_available=false,survey_dirty=false;std::string survey_report="Idle";
  bool adaptive_available=false,adaptive_dirty=false;std::string adaptive_report="Idle";
  bool recommendation_dirty=false;std::string recommendation_report="No evidence";
  bool power_trial_capable=false,power_trial_active=false,power_report_dirty=false;std::string power_report="No evidence";
  bool quality_dirty=false;std::string quality_report="No evidence";
  bool rf_dirty=false;std::string rf_report="v1;mask=000;registered=00;online=00;n=0;counts=000000000;";
  bool passive_available=false,passive_dirty=false;std::string passive_report="Idle";
  void status(const std::string &v){if(command_status!=v){command_status=v;command_dirty=true;}}
  uint32_t timeout_ms=900000,last_rx=0; bool received=false;
  void receive(size_t i,float value,uint32_t now) {
    if(i>=sensors.size())return;
    sensors[i].receive(value,now);last_rx=now;received=true;online=true;
  }
  void expire(uint32_t now) {
    for(auto &e:sensors)e.expire(now);
    for(auto *e:{&airtime_used,&airtime_limit,&airtime_wait,&airtime_override})e->expire(now);
    if(received && uint32_t(now-last_rx)>=timeout_ms) {
      received=false;online=false;
      for(auto &e:sensors){e.dirty=e.dirty||e.valid();e.received=false;}
    }
  }
};
inline Message hello(const Node &n) { Bytes b;uint_field(b,1,1);uint_field(b,2,15);str_field(b,3,"LoRa API Proxy 0.8.0-alpha17");str_field(b,4,n.name);return {2,std::move(b)}; }
inline Message device_info(const Node &n) { Bytes b;str_field(b,2,n.name);str_field(b,3,n.mac);str_field(b,4,"2026.11.0");str_field(b,6,"LoRa remote node (proxy)");str_field(b,8,"loraproxy.virtual_node");str_field(b,9,"0.8.0-alpha17");str_field(b,12,"LoRa API Proxy");str_field(b,13,n.friendly);return {10,std::move(b)}; }
inline Message sensor_info(const Entity &e) { const auto *schema=lora_api_wire::entity_schema(e.kind);if(!schema)return {};Bytes b;str_field(b,1,e.id);fixed_field(b,2,e.key);str_field(b,3,e.name);
 if(e.kind==lora_api_wire::EntityKind::Fan){using namespace lora_api_wire;uint_field(b,5,bool(e.actuator_traits&FAN_OSC));uint_field(b,6,bool(e.actuator_traits&FAN_SPEED));uint_field(b,7,bool(e.actuator_traits&FAN_DIR));uint_field(b,8,e.fan_speed_count);if(!e.icon.empty())str_field(b,10,e.icon);if(e.category)uint_field(b,11,e.category);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Lock){using namespace lora_api_wire;if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);uint_field(b,8,bool(e.actuator_traits&LOCK_ASSUMED));uint_field(b,9,bool(e.actuator_traits&LOCK_OPEN));return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Valve){using namespace lora_api_wire;if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);str_field(b,8,e.device_class);uint_field(b,9,bool(e.actuator_traits&VALVE_ASSUMED));uint_field(b,10,bool(e.actuator_traits&VALVE_POSITION));uint_field(b,11,bool(e.actuator_traits&VALVE_STOP));return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Climate){using namespace lora_api_wire;uint_field(b,5,bool(e.climate_flags&CL_CURRENT));uint_field(b,6,bool(e.climate_flags&(CL_DUAL|CL_DUAL_REQUIRED)));for(unsigned i=0;i<=6;i++)if(e.climate_modes&(1u<<i))uint_field(b,7,i);float_field(b,8,e.minimum);float_field(b,9,e.maximum);float_field(b,10,e.step);uint_field(b,12,bool(e.climate_flags&CL_ACTION));if(!e.icon.empty())str_field(b,19,e.icon);if(e.category)uint_field(b,20,e.category);float_field(b,21,e.climate_current_step);uint_field(b,27,e.climate_flags);uint_field(b,28,e.climate_unit);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Cover){using namespace lora_api_wire;auto t=e.cover_traits;uint_field(b,5,bool(t&COVER_ASSUMED));uint_field(b,6,bool(t&COVER_POSITION));uint_field(b,7,bool(t&COVER_TILT));str_field(b,8,e.device_class);if(!e.icon.empty())str_field(b,10,e.icon);if(e.category)uint_field(b,11,e.category);uint_field(b,12,bool(t&COVER_STOP));uint_field(b,14,bool(t&COVER_STOP_TILT));uint_field(b,15,bool(t&COVER_TOGGLE));return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Light){for(auto m:e.light_modes)uint_field(b,12,m);float_field(b,9,e.minimum);float_field(b,10,e.maximum);if(!e.icon.empty())str_field(b,14,e.icon);if(e.category)uint_field(b,15,e.category);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Select){if(!e.icon.empty())str_field(b,5,e.icon);for(const auto &o:e.options)str_field(b,6,o);if(e.category)uint_field(b,8,e.category);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Switch){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,8,e.category);str_field(b,9,e.device_class);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Button){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);str_field(b,8,e.device_class);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Number){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,12,e.category);float_field(b,6,e.minimum);float_field(b,7,e.maximum);float_field(b,8,e.step);str_field(b,11,e.unit);str_field(b,13,e.device_class);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Binary){if(!e.icon.empty())str_field(b,8,e.icon);if(e.category)uint_field(b,9,e.category);str_field(b,5,e.device_class);return {schema->info_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Text){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);str_field(b,8,e.device_class);return {schema->info_message,std::move(b)};}
 if(!e.icon.empty()){str_field(b,5,e.icon);}str_field(b,6,e.unit);uint_field(b,7,e.decimals);str_field(b,9,e.device_class);uint_field(b,10,e.state_class);if(e.diagnostic||e.category)uint_field(b,13,e.diagnostic?2:e.category);return {schema->info_message,std::move(b)}; }
inline void init_controls(Node &n){n.power.id="proxy_tx_power";n.power.name="LoRa TX power";n.power.key=entity_key(n.power.id);n.power.unit="dBm";n.interval.id="proxy_tx_interval";n.interval.name="LoRa transmission interval";n.interval.key=entity_key(n.interval.id);n.interval.unit="s";n.command_rtt.id="proxy_command_rtt";n.command_rtt.name="LoRa command latency";n.command_rtt.key=entity_key(n.command_rtt.id);n.command_rtt.unit="ms";n.command_rtt.diagnostic=true;
 auto init=[](Entity &e,const char *id,const char *name,const char *unit){e.id=id;e.name=name;e.key=entity_key(id);e.unit=unit;e.diagnostic=true;e.timeout_ms=420000;};
 init(n.airtime_used,"proxy_airtime_used","LoRa airtime used","ms");init(n.airtime_limit,"proxy_airtime_limit","LoRa airtime limit","ms");init(n.airtime_wait,"proxy_airtime_wait","LoRa airtime estimated wait","s");init(n.airtime_override,"proxy_airtime_override","LoRa laboratory override active","");}
inline Message number_info(const Entity &e,float lo,float hi,float step){Bytes b;str_field(b,1,e.id);fixed_field(b,2,e.key);str_field(b,3,e.name);float_field(b,6,lo);float_field(b,7,hi);float_field(b,8,step);uint_field(b,10,1);str_field(b,11,e.unit);return {49,std::move(b)};}
inline Message button_info(){Bytes b;str_field(b,1,"proxy_request_snapshot");fixed_field(b,2,entity_key("proxy_request_snapshot"));str_field(b,3,"LoRa request snapshot");uint_field(b,7,1);return {61,std::move(b)};}
inline Message ping_info(){Bytes b;str_field(b,1,"proxy_ping");fixed_field(b,2,entity_key("proxy_ping"));str_field(b,3,"LoRa ping");uint_field(b,7,2);return {61,std::move(b)};}
inline Message survey_button(bool start){Bytes b;const std::string id=start?"proxy_survey_start":"proxy_survey_cancel";str_field(b,1,id);fixed_field(b,2,entity_key(id));str_field(b,3,start?"LoRa link survey start":"LoRa link survey cancel");uint_field(b,7,2);return {61,std::move(b)};}
inline Message survey_info(){Bytes b;str_field(b,1,"proxy_survey_report");fixed_field(b,2,entity_key("proxy_survey_report"));str_field(b,3,"LoRa link survey report");uint_field(b,7,2);return {18,std::move(b)};}
inline Message survey_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_survey_report"));str_field(b,2,n.survey_report);return {27,std::move(b)};}
inline Message recommendation_info(){Bytes b;str_field(b,1,"proxy_rf_recommendation");fixed_field(b,2,entity_key("proxy_rf_recommendation"));str_field(b,3,"LoRa RF trial recommendation");uint_field(b,7,2);return {18,std::move(b)};}
inline Message recommendation_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_rf_recommendation"));str_field(b,2,n.recommendation_report);return {27,std::move(b)};}
inline Message adaptive_button(bool frequency){Bytes b;const std::string id=frequency?"proxy_adaptive_channel":"proxy_adaptive_phy";str_field(b,1,id);fixed_field(b,2,entity_key(id));str_field(b,3,frequency?"LoRa coordinated channel trial":"LoRa coordinated SF trial");uint_field(b,7,2);return {61,std::move(b)};}
inline Message adaptive_info(){Bytes b;str_field(b,1,"proxy_adaptive_status");fixed_field(b,2,entity_key("proxy_adaptive_status"));str_field(b,3,"LoRa coordinated trial status");uint_field(b,7,2);return {18,std::move(b)};}
inline Message adaptive_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_adaptive_status"));str_field(b,2,n.adaptive_report);return {27,std::move(b)};}
inline Message power_trial_button(){Bytes b;str_field(b,1,"proxy_power_trial");fixed_field(b,2,entity_key("proxy_power_trial"));str_field(b,3,"LoRa temporary TX reduction trial");uint_field(b,7,2);return {61,std::move(b)};}
inline Message power_report_info(){Bytes b;str_field(b,1,"proxy_power_recommendation");fixed_field(b,2,entity_key("proxy_power_recommendation"));str_field(b,3,"LoRa TX power recommendation");uint_field(b,7,2);return {18,std::move(b)};}
inline Message power_report_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_power_recommendation"));str_field(b,2,n.power_report);return {27,std::move(b)};}
inline Message quality_info(){Bytes b;str_field(b,1,"proxy_link_quality");fixed_field(b,2,entity_key("proxy_link_quality"));str_field(b,3,"LoRa link quality evidence");uint_field(b,7,2);return {18,std::move(b)};}
inline Message quality_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_link_quality"));str_field(b,2,n.quality_report);return {27,std::move(b)};}
inline Message rf_network_info(){Bytes b;str_field(b,1,"proxy_rf_network");fixed_field(b,2,entity_key("proxy_rf_network"));str_field(b,3,"LoRa network RF aggregation");uint_field(b,7,2);return {18,std::move(b)};}
inline Message rf_network_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_rf_network"));str_field(b,2,n.rf_report);return {27,std::move(b)};}
inline Message passive_button(){Bytes b;str_field(b,1,"proxy_passive_start");fixed_field(b,2,entity_key("proxy_passive_start"));str_field(b,3,"LoRa passive survey start");uint_field(b,7,2);return {61,std::move(b)};}
inline Message passive_info(){Bytes b;str_field(b,1,"proxy_passive_report");fixed_field(b,2,entity_key("proxy_passive_report"));str_field(b,3,"LoRa passive survey report");uint_field(b,7,2);return {18,std::move(b)};}
inline Message passive_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_passive_report"));str_field(b,2,n.passive_report);return {27,std::move(b)};}
inline std::string passive_report_text(const lora_api_wire::Receipt &r){
 // Canonical plan and sample profile are fixed by protocol; no per-bin frequencies on air.
 std::string s="v1;58.6kHz;8;-95dBm;"+std::to_string(r.epoch)+":"+std::to_string(r.sequence)+";";const char *hex="0123456789abcdef";
 for(auto b:r.passive_bins){s+=hex[b>>4];s+=hex[b&15];}return s;
}

inline Message lab_button(bool enable){Bytes b;const std::string id=enable?"proxy_lab_enable":"proxy_lab_disable";str_field(b,1,id);fixed_field(b,2,entity_key(id));str_field(b,3,enable?"LoRa enable laboratory airtime override":"LoRa disable laboratory airtime override");uint_field(b,7,1);return {61,std::move(b)};}
inline Message command_info(){Bytes b;str_field(b,1,"proxy_command_status");fixed_field(b,2,entity_key("proxy_command_status"));str_field(b,3,"LoRa command status");uint_field(b,7,2);return {18,std::move(b)};}
inline Message command_state(const Node &n){Bytes b;fixed_field(b,1,entity_key("proxy_command_status"));str_field(b,2,n.command_status);return {27,std::move(b)};}
inline Message number_state(const Entity &e){Bytes b;fixed_field(b,1,e.key);if(e.valid())float_field(b,2,e.value);else uint_field(b,3,1);return {50,std::move(b)};}
// Command fields: fixed32 key and float value; proto3 omits zero values.
inline bool parse_command(const Message &m,uint32_t &key,float &value){
 if(m.type!=51&&m.type!=62&&m.type!=33)return false;
 size_t pos=0;bool got=false,got_value=false;value=0;key=0;
 while(pos<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,pos,tag))return false;
  if(tag==13||(tag==21&&m.type==51)){if(m.data.size()-pos<4)return false;uint32_t x=0;for(unsigned i=0;i<4;i++)x|=uint32_t(m.data[pos++])<<(8*i);if(tag==13){if(got)return false;key=x;got=true;}else{if(got_value)return false;std::memcpy(&value,&x,4);got_value=true;}}
  else if(tag==16&&m.type==33){uint64_t x;if(got_value||!read_varint(m.data,pos,x)||x>1)return false;value=float(x);got_value=true;}
  else if(tag==(m.type==62?16u:24u)){uint64_t dev;if(!read_varint(m.data,pos,dev)||dev!=0)return false;}
  else return false;
 }
 return got&&std::isfinite(value);
}
inline bool parse_climate_command(const Message &m,uint32_t &key,lora_api_wire::ClimateCommand &c){
 using namespace lora_api_wire;if(m.type!=48)return false;c={};key=0;size_t p=0;uint32_t seen=0;
 while(p<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,p,tag)||!(tag>>3)||tag>>3>24)return false;unsigned f=tag>>3,w=tag&7;if(seen&(1u<<f))return false;seen|=1u<<f;
  if(f==1||f==5||f==7||f==9){if(w!=5||m.data.size()-p<4)return false;if(f==1)key=get32(m.data.data()+p);else c.temps[(f-5)/2]=get_float(m.data.data()+p);p+=4;continue;}
  uint64_t x;if(w!=0||!read_varint(m.data,p,x))return false;
  if(f==3){if(x>6)return false;c.mode=uint8_t(x);}else if(f==2||f==4||f==6||f==8){if(x>1)return false;if(x)c.flags|=1u<<(f/2-1);}else if(f==24){if(x)return false;}else return false;
 }
 return key&&basic_climate_command(c);
}
inline bool parse_cover_command(const Message &m,uint32_t &key,float &value){
 using namespace lora_api_wire;if(m.type!=30)return false;key=0;uint16_t seen=0;size_t p=0;uint8_t flags=0,legacy=0;bool has_legacy=false;float pos=0,tilt=0;
 while(p<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,p,tag)||!(tag>>3)||tag>>3>11)return false;
  unsigned f=tag>>3,w=tag&7;if(seen&(1u<<f))return false;seen|=1u<<f;
  if(f==1||f==5||f==7){if(w!=5||m.data.size()-p<4)return false;if(f==1)key=get32(m.data.data()+p);else (f==5?pos:tilt)=get_float(m.data.data()+p);p+=4;continue;}
  uint64_t x;if(w!=0||!read_varint(m.data,p,x))return false;
  if(f==3){if(x>2)return false;legacy=uint8_t(x);continue;}if(x>1)return false;
  if(f==9){if(x)return false;continue;}
  if(f==2)has_legacy=x;else if(x){if(f==4)flags|=CV_POSITION;else if(f==6)flags|=CV_TILT;else if(f==8)flags|=CV_STOP;else if(f==10)flags|=CV_STOP_TILT;else if(f==11)flags|=CV_TOGGLE;else return false;}
 }
 if(!(seen&2)||!key)return false;
 if(has_legacy){if(flags)return false;if(legacy==2)flags=CV_STOP;else {flags=CV_POSITION;pos=legacy==0?1:0;}}
 auto a=(flags&CV_POSITION)?cover_percent(pos):0;auto b=(flags&CV_TILT)?cover_percent(tilt):0;
 if(a==255||b==255)return false;
 value=pack24(flags,a,b);return valid_cover_command(value);
}
inline bool parse_light_command(const Message &m,uint32_t &key,lora_api_wire::LightCommand &l){
 if(m.type!=32)return false;
 l={};key=0;size_t p=0;uint32_t seen=0;bool got=false;
 while(p<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,p,tag)||tag>>3>28||!(tag>>3))return false;
  unsigned f=tag>>3,w=tag&7;if(seen&(1u<<f))return false;seen|=1u<<f;
  if(f==1){if(w!=5||m.data.size()-p<4)return false;for(unsigned i=0;i<4;i++)key|=uint32_t(m.data[p++])<<(8*i);got=true;continue;}
  int ix=-1;switch(f){case 5:ix=0;break;case 7:ix=1;break;case 8:ix=2;break;case 9:ix=3;break;case 11:ix=4;break;case 13:ix=5;break;case 21:ix=6;break;case 25:ix=7;break;case 27:ix=8;break;default:break;}
  if(ix>=0){if(w!=5||m.data.size()-p<4)return false;l.v[ix]=lora_api_wire::get_float(m.data.data()+p);p+=4;continue;}
  if(f==19){uint64_t len;if(w!=2||!read_varint(m.data,p,len)||len>m.data.size()-p)return false;if(len!=0)return false;continue;}
  uint64_t x;if(w!=0||!read_varint(m.data,p,x))return false;
  int flag=-1;switch(f){case 2:flag=0;break;case 4:flag=1;break;case 6:flag=2;break;case 10:flag=3;break;case 12:flag=4;break;case 14:flag=5;break;case 20:flag=6;break;case 22:flag=7;break;case 24:flag=8;break;case 26:flag=9;break;default:break;}
  if(flag>=0){if(x>1)return false;if(x)l.flags|=1u<<flag;continue;}
  if(f==3){if(x>1)return false;l.on=uint8_t(x);}else if(f==15){if(x>3600000)return false;l.transition=uint32_t(x);}else if(f==23){if(x>255)return false;l.mode=uint8_t(x);}else if(f==16||f==17||f==18||f==28){if(x)return false;}else return false;
 }
 return got&&lora_api_wire::basic_light_command(l);
}
inline bool parse_select_command(const Message &m,uint32_t &key,std::string &option){
 if(m.type!=54)return false;
 size_t pos=0;bool got_key=false,got_option=false;key=0;option.clear();
 while(pos<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,pos,tag))return false;
  if(tag==13){if(got_key||m.data.size()-pos<4)return false;for(unsigned i=0;i<4;i++)key|=uint32_t(m.data[pos++])<<(8*i);got_key=true;}
  else if(tag==18){uint64_t len;if(got_option||!read_varint(m.data,pos,len)||!len||len>lora_api_wire::MAX_TEXT_BYTES||len>m.data.size()-pos)return false;option.assign(reinterpret_cast<const char*>(m.data.data()+pos),size_t(len));pos+=size_t(len);got_option=true;}
  else if(tag==24){uint64_t dev;if(!read_varint(m.data,pos,dev)||dev)return false;}else return false;
 }
 return got_key&&got_option&&lora_api_wire::valid_text(option);
}
// Parse the native request once, using the same schema that identifies its radio operation.
// A Select label is resolved against the target entity's options only after key lookup.
struct EntityRequest {
 uint32_t key=0;float value=0;std::string option;
 lora_api_wire::LightCommand light{};lora_api_wire::ClimateCommand climate{};
};
inline bool parse_additional_command(const Message &m,uint32_t &key,float &value){
 using namespace lora_api_wire;key=0;value=0;size_t p=0;uint32_t seen=0;uint8_t mask=0,flags=0;uint16_t speed=0;float pos=0;bool stop=false,has_pos=false;uint8_t lock=0;
 while(p<m.data.size()){
  uint64_t tag;if(!read_varint(m.data,p,tag)||!(tag>>3)||tag>>3>14)return false;unsigned f=tag>>3,w=tag&7;if(seen&(1u<<f))return false;seen|=1u<<f;
  if(f==1||(m.type==111&&f==3)){if(w!=5||m.data.size()-p<4)return false;if(f==1)key=get32(m.data.data()+p);else pos=get_float(m.data.data()+p);p+=4;continue;}
  uint64_t x;if(w!=0||!read_varint(m.data,p,x))return false;
  if(m.type==31){switch(f){case 2:case 6:case 8:case 10:if(x>1)return false;if(x)mask|=(f==2?FN_ON:f==6?FN_OSC:f==8?FN_DIR:FN_SPEED);break;case 3:case 7:case 9:if(x>1)return false;if(x)flags|=(f==3?FN_ON:f==7?FN_OSC:FN_DIR);break;case 11:if(x>65535)return false;speed=uint16_t(x);break;case 14:if(x)return false;break;default:return false;}}
  else if(m.type==60){if(f==2&&x<=2)lock=uint8_t(x);else if((f==3||f==5)&&!x){}else return false;}
  else if(m.type==111){if(x>1)return false;if(f==2)has_pos=x;else if(f==4)stop=x;else if(f!=5||x)return false;}
  else return false;
 }
 if(!key)return false;
 if(m.type==31){value=fan_pack_command(mask,flags,speed);return fan_command(value,mask,flags,speed);}
 if(m.type==60){value=lock;return true;}
 if(m.type==111){if(stop==has_pos||(!has_pos&&(seen&(1u<<3))))return false;auto q=has_pos?cover_percent(pos):0;if(q==255)return false;value=pack24(stop?CV_STOP:CV_POSITION,q,0);return true;}
 return false;
}
inline bool parse_entity_request(const Message &m,EntityRequest &out){
 using namespace lora_api_wire;
 const auto *schema=native_command_schema(m.type);if(!schema)return false;
 EntityRequest r;bool ok=false;
 switch(schema->command){
 case Operation::SetClimate:ok=parse_climate_command(m,r.key,r.climate);break;
 case Operation::SetLight:ok=parse_light_command(m,r.key,r.light);break;
 case Operation::SetSelect:ok=parse_select_command(m,r.key,r.option);break;
 case Operation::SetCover:ok=parse_cover_command(m,r.key,r.value);break;
 case Operation::SetFan:case Operation::SetLock:case Operation::SetValve:ok=parse_additional_command(m,r.key,r.value);break;
 default:ok=parse_command(m,r.key,r.value);break;
 }
 if(ok)out=std::move(r);
 return ok;
}
inline Messages entities(const Node &n) {Messages m;for(const auto &e:n.sensors)m.push_back(sensor_info(e));if(n.bidirectional){m.push_back(number_info(n.power,-3,n.max_power,1));m.push_back(number_info(n.interval,60,600,1));m.push_back(button_info());if(n.immediate){m.push_back(ping_info());if(n.survey_available){m.push_back(survey_button(true));m.push_back(survey_button(false));m.push_back(survey_info());m.push_back(rf_network_info());m.push_back(quality_info());m.push_back(recommendation_info());if(n.adaptive_available){m.push_back(adaptive_button(true));m.push_back(adaptive_button(false));m.push_back(adaptive_info());}m.push_back(power_report_info());if(n.power_trial_capable)m.push_back(power_trial_button());}if(n.passive_available){m.push_back(passive_button());m.push_back(passive_info());}m.push_back(sensor_info(n.command_rtt));if(n.airtime){for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})m.push_back(sensor_info(*e));if(n.lab_override_allowed){m.push_back(lab_button(true));m.push_back(lab_button(false));}}}m.push_back(command_info());}m.push_back({19,{}});return m;}
// CoverStateResponse has no missing_state flag. HA rounds position/tilt;
// do not send NaN or fabricate a position for an unavailable cover.
inline bool cover_available(const Entity &e){using namespace lora_api_wire;uint8_t p,t,o;return e.valid()&&cover_state(e.value,p,t,o)&&p<=100&&(!(e.cover_traits&COVER_TILT)||t<=100);}
inline bool native_state_available(const Entity &e){using namespace lora_api_wire;if(e.kind==EntityKind::Cover)return cover_available(e);if(e.kind==EntityKind::Fan)return e.valid();if(e.kind==EntityKind::Valve){uint8_t p,o;return e.valid()&&valve_state(e.value,p,o)&&p<=100;}return true;}
inline Message sensor_state(const Entity &e) {const auto *schema=lora_api_wire::entity_schema(e.kind);if(!schema)return {};Bytes b;fixed_field(b,1,e.key);
 if(e.kind==lora_api_wire::EntityKind::Fan){using namespace lora_api_wire;uint8_t flags=0,lo=0,hi=0;if(!e.valid()||!unpack24(e.value,flags,lo,hi))return {};uint_field(b,2,bool(flags&1));uint_field(b,3,bool(flags&2));uint_field(b,5,bool(flags&4));uint_field(b,6,uint16_t(lo)|(uint16_t(hi)<<8));return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Lock){uint_field(b,2,e.valid()?uint8_t(e.value):0);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Valve){using namespace lora_api_wire;uint8_t p,o;if(!e.valid()||!valve_state(e.value,p,o)||p>100)return {};float_field(b,2,p/100.0f);uint_field(b,3,o);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Climate){using namespace lora_api_wire;const auto &s=e.climate_state;if(!e.valid()||s[0]==255){uint_field(b,17,1);return {schema->state_message,std::move(b)};}uint_field(b,2,s[0]);if(e.climate_flags&CL_CURRENT)float_field(b,3,get_float(s.data()+2));if(e.climate_flags&(CL_DUAL|CL_DUAL_REQUIRED)){float_field(b,5,get_float(s.data()+6));float_field(b,6,get_float(s.data()+10));}else float_field(b,4,get_float(s.data()+6));if(e.climate_flags&CL_ACTION)uint_field(b,8,s[1]);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Cover){using namespace lora_api_wire;uint8_t p=255,t=255,o=0;if(e.valid())cover_state(e.value,p,t,o);if(p!=255)uint_field(b,2,p==0);float_field(b,3,p==255?NAN:p/100.0f);float_field(b,4,t==255?0.0f:t/100.0f);uint_field(b,5,o);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Light){const auto &s=e.light_state;uint_field(b,2,e.valid()&&s[1]);uint_field(b,11,s[0]);float_field(b,3,s[2]/255.0f);float_field(b,10,s[3]/255.0f);for(unsigned i=0;i<4;++i)float_field(b,4+i,s[4+i]/255.0f);float_field(b,8,float(uint16_t(s[10])|(uint16_t(s[11])<<8)));float_field(b,12,s[8]/255.0f);float_field(b,13,s[9]/255.0f);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Select){if(e.valid()&&lora_api_wire::select_allowed(e.value,e.options.size()))str_field(b,2,e.options[size_t(e.value)]);else uint_field(b,3,1);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Switch){if(e.valid())uint_field(b,2,e.value!=0);else uint_field(b,4,1);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Number){if(e.valid())float_field(b,2,e.value);else uint_field(b,3,1);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Binary){if(e.valid())uint_field(b,2,e.value!=0);else uint_field(b,3,1);return {schema->state_message,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Text){if(e.valid())str_field(b,2,e.text);else uint_field(b,3,1);return {schema->state_message,std::move(b)};}
 if(e.valid())float_field(b,2,e.value);else uint_field(b,3,1);return {schema->state_message,std::move(b)};}
inline Messages states(const Node &n) {Messages m;for(const auto &e:n.sensors)if(lora_api_wire::has_entity_state(e.kind)&&native_state_available(e))m.push_back(sensor_state(e));if(n.bidirectional){m.push_back(number_state(n.power));m.push_back(number_state(n.interval));m.push_back(command_state(n));if(n.immediate){m.push_back(sensor_state(n.command_rtt));if(n.survey_available){m.push_back(survey_state(n));m.push_back(rf_network_state(n));m.push_back(quality_state(n));m.push_back(recommendation_state(n));if(n.adaptive_available)m.push_back(adaptive_state(n));m.push_back(power_report_state(n));}if(n.passive_available)m.push_back(passive_state(n));if(n.airtime)for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})m.push_back(sensor_state(*e));}}return m;}
struct SessionState {bool greeted=false, subscribed=false, closing=false;};
struct Result {Messages replies;bool valid=true;};
inline Result dispatch(Node &n,SessionState &s,const Message &msg) {
  if(!n.online||s.closing)return {{},false};
  if(msg.type==5){s.closing=true;return {{{6,{}}},true};}
  if(msg.type==7)return {{{8,{}}},true};
  if(!s.greeted){if(msg.type!=1)return {{},false};s.greeted=true;return {{hello(n)},true};}
  switch(msg.type){
    case 1:return {{},false};
    case 9:return {{device_info(n)},true};
    case 149:return {{{150,{}}},true};
    case 11:return {entities(n),true};
    case 20:s.subscribed=true;return {states(n),true};
    default:return {}; // No actuators, services or log subscription advertised in this version.
  }
}
} // namespace
