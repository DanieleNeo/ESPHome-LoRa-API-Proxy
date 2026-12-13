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
inline Message hello(const Node &n) { Bytes b;uint_field(b,1,1);uint_field(b,2,15);str_field(b,3,"LoRa API Proxy 0.6.0-alpha7");str_field(b,4,n.name);return {2,std::move(b)}; }
inline Message device_info(const Node &n) { Bytes b;str_field(b,2,n.name);str_field(b,3,n.mac);str_field(b,4,"2026.11.0");str_field(b,6,"LoRa remote node (proxy)");str_field(b,8,"loraproxy.virtual_node");str_field(b,9,"0.6.0-alpha7");str_field(b,12,"LoRa API Proxy");str_field(b,13,n.friendly);return {10,std::move(b)}; }
inline Message sensor_info(const Entity &e) { Bytes b;str_field(b,1,e.id);fixed_field(b,2,e.key);str_field(b,3,e.name);
 if(e.kind==lora_api_wire::EntityKind::Select){if(!e.icon.empty())str_field(b,5,e.icon);for(const auto &o:e.options)str_field(b,6,o);if(e.category)uint_field(b,8,e.category);return {52,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Switch){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,8,e.category);str_field(b,9,e.device_class);return {17,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Button){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);str_field(b,8,e.device_class);return {61,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Number){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,12,e.category);float_field(b,6,e.minimum);float_field(b,7,e.maximum);float_field(b,8,e.step);str_field(b,11,e.unit);str_field(b,13,e.device_class);return {49,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Binary){if(!e.icon.empty())str_field(b,8,e.icon);if(e.category)uint_field(b,9,e.category);str_field(b,5,e.device_class);return {12,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Text){if(!e.icon.empty())str_field(b,5,e.icon);if(e.category)uint_field(b,7,e.category);str_field(b,8,e.device_class);return {18,std::move(b)};}
 if(!e.icon.empty()){str_field(b,5,e.icon);}str_field(b,6,e.unit);uint_field(b,7,e.decimals);str_field(b,9,e.device_class);uint_field(b,10,e.state_class);if(e.diagnostic||e.category)uint_field(b,13,e.diagnostic?2:e.category);return {16,std::move(b)}; }
inline void init_controls(Node &n){n.power.id="proxy_tx_power";n.power.name="LoRa TX power";n.power.key=entity_key(n.power.id);n.power.unit="dBm";n.interval.id="proxy_tx_interval";n.interval.name="LoRa transmission interval";n.interval.key=entity_key(n.interval.id);n.interval.unit="s";n.command_rtt.id="proxy_command_rtt";n.command_rtt.name="LoRa command latency";n.command_rtt.key=entity_key(n.command_rtt.id);n.command_rtt.unit="ms";n.command_rtt.diagnostic=true;
 auto init=[](Entity &e,const char *id,const char *name,const char *unit){e.id=id;e.name=name;e.key=entity_key(id);e.unit=unit;e.diagnostic=true;e.timeout_ms=420000;};
 init(n.airtime_used,"proxy_airtime_used","LoRa airtime used","ms");init(n.airtime_limit,"proxy_airtime_limit","LoRa airtime limit","ms");init(n.airtime_wait,"proxy_airtime_wait","LoRa airtime estimated wait","s");init(n.airtime_override,"proxy_airtime_override","LoRa laboratory override active","");}
inline Message number_info(const Entity &e,float lo,float hi,float step){Bytes b;str_field(b,1,e.id);fixed_field(b,2,e.key);str_field(b,3,e.name);float_field(b,6,lo);float_field(b,7,hi);float_field(b,8,step);uint_field(b,10,1);str_field(b,11,e.unit);return {49,std::move(b)};}
inline Message button_info(){Bytes b;str_field(b,1,"proxy_request_snapshot");fixed_field(b,2,entity_key("proxy_request_snapshot"));str_field(b,3,"LoRa request snapshot");uint_field(b,7,1);return {61,std::move(b)};}
inline Message ping_info(){Bytes b;str_field(b,1,"proxy_ping");fixed_field(b,2,entity_key("proxy_ping"));str_field(b,3,"LoRa ping");uint_field(b,7,2);return {61,std::move(b)};}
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
inline Messages entities(const Node &n) {Messages m;for(const auto &e:n.sensors)m.push_back(sensor_info(e));if(n.bidirectional){m.push_back(number_info(n.power,-3,n.max_power,1));m.push_back(number_info(n.interval,60,600,1));m.push_back(button_info());if(n.immediate){m.push_back(ping_info());m.push_back(sensor_info(n.command_rtt));if(n.airtime){for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})m.push_back(sensor_info(*e));if(n.lab_override_allowed){m.push_back(lab_button(true));m.push_back(lab_button(false));}}}m.push_back(command_info());}m.push_back({19,{}});return m;}
inline Message sensor_state(const Entity &e) {Bytes b;fixed_field(b,1,e.key);
 if(e.kind==lora_api_wire::EntityKind::Select){if(e.valid()&&lora_api_wire::select_allowed(e.value,e.options.size()))str_field(b,2,e.options[size_t(e.value)]);else uint_field(b,3,1);return {53,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Switch){if(e.valid())uint_field(b,2,e.value!=0);else uint_field(b,4,1);return {26,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Number){if(e.valid())float_field(b,2,e.value);else uint_field(b,3,1);return {50,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Binary){if(e.valid())uint_field(b,2,e.value!=0);else uint_field(b,3,1);return {21,std::move(b)};}
 if(e.kind==lora_api_wire::EntityKind::Text){if(e.valid())str_field(b,2,e.text);else uint_field(b,3,1);return {27,std::move(b)};}
 if(e.valid())float_field(b,2,e.value);else uint_field(b,3,1);return {25,std::move(b)};}
inline Messages states(const Node &n) {Messages m;for(const auto &e:n.sensors)if(e.kind!=lora_api_wire::EntityKind::Button)m.push_back(sensor_state(e));if(n.bidirectional){m.push_back(number_state(n.power));m.push_back(number_state(n.interval));m.push_back(command_state(n));if(n.immediate){m.push_back(sensor_state(n.command_rtt));if(n.airtime)for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})m.push_back(sensor_state(*e));}}return m;}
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
