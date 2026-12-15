#pragma once
#include <array>
#include <vector>
#include <string>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <limits>
#include <set>
#include <algorithm>
namespace esphome::lora_api_wire {
using Bytes = std::vector<uint8_t>;
using Mac = std::array<uint8_t,6>;
constexpr size_t CHUNK=160, MAX_CHUNKS=8, HEADER=18, TAG_SIZE=16, MAX_ENTITIES=32;
constexpr size_t LEGACY_CHUNKS=4, LEGACY_ENTITIES=16, MAX_DESCRIPTOR=CHUNK*MAX_CHUNKS, LEGACY_DESCRIPTOR=CHUNK*LEGACY_CHUNKS;
constexpr uint32_t EXTENDED_ASSEMBLY_MS=60000, ASSEMBLY_IDLE_MS=10000, EXTENDED_RETRY_HOLD_MS=20000;
inline void put32(Bytes &b,uint32_t v){for(int i=0;i<4;i++) b.push_back(uint8_t(v>>(8*i)));}
inline uint32_t get32(const uint8_t *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline bool putstr(Bytes &b,const std::string &s,size_t max){if(s.size()>max)return false;b.push_back(uint8_t(s.size()));b.insert(b.end(),s.begin(),s.end());return true;}
inline bool getstr(const Bytes &b,size_t &p,std::string &s,size_t max){if(p>=b.size())return false;size_t n=b[p++];if(n>max||n>b.size()-p)return false;s.assign(reinterpret_cast<const char*>(b.data()+p),n);p+=n;return s.find('\0')==std::string::npos;}
inline bool valid_id(const std::string &s,bool hostname=false){if(s.empty()||s.size()>31)return false;for(char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c==(hostname?'-':'_')))return false;return true;}
enum class EntityKind:uint8_t { Numeric=0, Binary=1, Text=2, Switch=3, Button=4, Number=5, Select=6, Light=7, Cover=8, Climate=9, Fan=10, Lock=11, Valve=12 };
constexpr size_t MAX_TEXT_BYTES=64;
struct Field {
 std::string id,name,unit,cls;uint8_t decimals=0;float value=std::numeric_limits<float>::quiet_NaN();
 EntityKind kind=EntityKind::Numeric;std::string text;bool text_valid=false;
 float minimum=0,maximum=0,step=0;
 std::vector<std::string> options;
 uint8_t cover_traits=0, actuator_traits=0;uint16_t fan_speed_count=0;
 uint8_t climate_modes=0,climate_flags=0,climate_unit=0;float climate_current_step=0.1f;
 std::array<uint8_t,14> climate_state{255}; // mode, action, current, target/low, high (float LE)
 std::vector<uint8_t> light_modes;
 std::array<uint8_t,12> light_state{}; // mode,on,brightness,color brightness,R,G,B,W,CW,WW,mired LE16
 std::string icon;uint8_t category=0,state_class=1;
 Field()=default;
 Field(std::string i,std::string n,std::string u,std::string c,uint8_t d,float v):id(std::move(i)),name(std::move(n)),unit(std::move(u)),cls(std::move(c)),decimals(d),value(v){}
};
struct Snapshot {std::string name,friendly;std::vector<Field> fields;bool extended=false;};
inline bool encode(const Snapshot &s,Bytes &b,bool neutral=false){b.clear();if(!valid_id(s.name,true)||!putstr(b,s.name,31)||!putstr(b,s.friendly,63)||s.fields.empty()||s.fields.size()>LEGACY_ENTITIES)return false;b.push_back(s.fields.size());std::array<const std::string*,LEGACY_ENTITIES> ids{};size_t used=0;for(const auto &f:s.fields){if(f.kind!=EntityKind::Numeric||!valid_id(f.id)||std::any_of(ids.begin(),ids.begin()+used,[&](auto id){return *id==f.id;})||!putstr(b,f.id,31)||!putstr(b,f.name,63)||!putstr(b,f.unit,16)||!putstr(b,f.cls,24)||f.decimals>7)return false;ids[used++]=&f.id;b.push_back(f.decimals);uint32_t bits;if(neutral)bits=0;else std::memcpy(&bits,&f.value,4);put32(b,bits);}return b.size()<=LEGACY_DESCRIPTOR;}
inline bool decode(const Bytes &b,Snapshot &out){if(b.size()>LEGACY_DESCRIPTOR)return false;Snapshot s;size_t p=0;if(!getstr(b,p,s.name,31)||!valid_id(s.name,true)||!getstr(b,p,s.friendly,63)||p>=b.size())return false;size_t n=b[p++];if(n==0||n>LEGACY_ENTITIES)return false;s.fields.reserve(n);for(size_t i=0;i<n;i++){Field f;if(!getstr(b,p,f.id,31)||!valid_id(f.id)||std::any_of(s.fields.begin(),s.fields.end(),[&](const Field &old){return old.id==f.id;})||!getstr(b,p,f.name,63)||!getstr(b,p,f.unit,16)||!getstr(b,p,f.cls,24)||b.size()-p<5)return false;f.decimals=b[p++];if(f.decimals>7)return false;uint32_t bits=get32(b.data()+p);p+=4;std::memcpy(&f.value,&bits,4);if(!std::isfinite(f.value))f.value=std::numeric_limits<float>::quiet_NaN();s.fields.push_back(std::move(f));}if(p!=b.size())return false;out=std::move(s);return true;}
// v1–v4 share this authenticated, fixed-size little-endian wire header.
// Alpha5 extends the data fragment count, not the header layout.
// Do not change field sizes without a protocol version bump.
struct Header {Mac mac{};uint32_t boot=0,seq=0;uint8_t index=0,count=0,version=1;};
inline Bytes header(const Header &h){Bytes b{0x4c,h.version};b.insert(b.end(),h.mac.begin(),h.mac.end());put32(b,h.boot);put32(b,h.seq);b.push_back(h.index);b.push_back(h.count);return b;}
inline bool parse_header(const Bytes &b,Header &h){if(b.size()<=HEADER+TAG_SIZE||b.size()>HEADER+TAG_SIZE+CHUNK||b[0]!=0x4c||(b[1]<1||b[1]>5))return false;h.version=b[1];std::copy_n(b.begin()+2,6,h.mac.begin());h.boot=get32(b.data()+8);h.seq=get32(b.data()+12);h.index=b[16];h.count=b[17];size_t len=b.size()-HEADER-TAG_SIZE;return h.boot&&h.seq&&h.count&&h.count<=((h.version==2||h.version==3||h.version==5)?1:MAX_CHUNKS)&&h.index<h.count&&(h.index+1==h.count||len==CHUNK);}
// GCM nonce uniqueness depends on a durably reserved boot epoch and a non-wrapping sequence.
// A retransmission must retain the identical header and plaintext.
inline std::array<uint8_t,12> nonce(const Header &h){std::array<uint8_t,12> n{};for(unsigned i=0;i<4;i++){n[i]=uint8_t(h.boot>>(i*8));n[4+i]=uint8_t(h.seq>>(i*8));}n[8]=h.index;n[9]=h.mac[3];n[10]=h.mac[4];n[11]=h.mac[5];return n;}
// Authenticate each fragment before buffering it. Each reassembly context deliberately binds one MAC; the gateway owns one context per peer.
// A completed sequence cannot be applied twice; the gateway additionally persists its watermark.
struct Assembly {Mac mac{};bool bound=false;uint32_t boot=0,seq=0,last=0,started=0;uint8_t count=0;bool finished=false;Bytes buffer;size_t tail_size=0;uint16_t mask=0;
 bool expired(uint32_t now)const{return count>LEGACY_CHUNKS?(uint32_t(now-started)>EXTENDED_ASSEMBLY_MS||uint32_t(now-last)>ASSEMBLY_IDLE_MS):uint32_t(now-started)>30000u;}
 bool radio_hold(uint32_t now)const{return bound&&!finished&&uint32_t(now-last)<(count>LEGACY_CHUNKS?EXTENDED_RETRY_HOLD_MS:ASSEMBLY_IDLE_MS);}
 // Reclaim abandoned partial buffers without forgetting the replay floor.
 void release_expired(uint32_t now){if(bound&&!finished&&count&&expired(now)){Bytes{}.swap(buffer);mask=0;tail_size=0;}}
 // A complete message that was not durably accepted may be retried.
 void retry_uncommitted(){finished=false;mask=0;tail_size=0;Bytes{}.swap(buffer);}
 bool accept(const Header &h,const Bytes &plain,uint32_t now,Bytes &out){
  if(!h.boot||!h.seq||!h.count||h.count>MAX_CHUNKS||h.index>=h.count||plain.empty()||plain.size()>CHUNK||(h.index+1<h.count&&plain.size()!=CHUNK))return false;
  if(bound&&mac!=h.mac)return false;
  if(!bound){mac=h.mac;bound=true;}
  if(h.boot<boot||(h.boot==boot&&h.seq<seq))return false;
  const bool restart=count>LEGACY_CHUNKS&&h.count==count&&h.index==0&&(mask&1)&&uint32_t(now-last)>=6000u;
  if(h.boot!=boot||h.seq!=seq||(!finished&&(expired(now)||restart))){boot=h.boot;seq=h.seq;count=h.count;mask=0;finished=false;buffer.clear();tail_size=0;started=last=now;}
  if(finished||count!=h.count||expired(now))return false;
  uint16_t bit=uint16_t(1u<<h.index);if(mask&bit)return false;
  if(buffer.empty())buffer.resize(count==1?plain.size():size_t(count)*CHUNK);
  std::copy(plain.begin(),plain.end(),buffer.begin()+size_t(h.index)*CHUNK);if(h.index+1==count)tail_size=plain.size();mask|=bit;last=now;
  if(mask!=uint16_t((1u<<count)-1))return false;
  buffer.resize(size_t(count-1)*CHUNK+tail_size);out=std::move(buffer);finished=true;return true;
 }
};
}
