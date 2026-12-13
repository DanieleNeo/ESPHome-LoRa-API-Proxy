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
constexpr size_t CHUNK=160, MAX_CHUNKS=4, HEADER=18, TAG_SIZE=16, MAX_ENTITIES=16;
inline void put32(Bytes &b,uint32_t v){for(int i=0;i<4;i++) b.push_back(uint8_t(v>>(8*i)));}
inline uint32_t get32(const uint8_t *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline bool putstr(Bytes &b,const std::string &s,size_t max){if(s.size()>max)return false;b.push_back(uint8_t(s.size()));b.insert(b.end(),s.begin(),s.end());return true;}
inline bool getstr(const Bytes &b,size_t &p,std::string &s,size_t max){if(p>=b.size())return false;size_t n=b[p++];if(n>max||n>b.size()-p)return false;s.assign(reinterpret_cast<const char*>(b.data()+p),n);p+=n;return s.find('\0')==std::string::npos;}
inline bool valid_id(const std::string &s,bool hostname=false){if(s.empty()||s.size()>31)return false;for(char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c==(hostname?'-':'_')))return false;return true;}
enum class EntityKind:uint8_t { Numeric=0, Binary=1, Text=2, Switch=3, Button=4, Number=5 };
constexpr size_t MAX_TEXT_BYTES=64;
struct Field {
 std::string id,name,unit,cls;uint8_t decimals=0;float value=std::numeric_limits<float>::quiet_NaN();
 EntityKind kind=EntityKind::Numeric;std::string text;bool text_valid=false;
 float minimum=0,maximum=0,step=0;
 Field()=default;
 Field(std::string i,std::string n,std::string u,std::string c,uint8_t d,float v):id(std::move(i)),name(std::move(n)),unit(std::move(u)),cls(std::move(c)),decimals(d),value(v){}
};
struct Snapshot {std::string name,friendly;std::vector<Field> fields;};
inline bool encode(const Snapshot &s,Bytes &b){b.clear();if(!valid_id(s.name,true)||!putstr(b,s.name,31)||!putstr(b,s.friendly,63)||s.fields.empty()||s.fields.size()>MAX_ENTITIES)return false;b.push_back(s.fields.size());std::set<std::string> ids;for(const auto &f:s.fields){if(f.kind!=EntityKind::Numeric||!valid_id(f.id)||!ids.insert(f.id).second||!putstr(b,f.id,31)||!putstr(b,f.name,63)||!putstr(b,f.unit,16)||!putstr(b,f.cls,24)||f.decimals>7)return false;b.push_back(f.decimals);uint32_t bits;std::memcpy(&bits,&f.value,4);put32(b,bits);}return b.size()<=CHUNK*MAX_CHUNKS;}
inline bool decode(const Bytes &b,Snapshot &out){Snapshot s;size_t p=0;if(!getstr(b,p,s.name,31)||!valid_id(s.name,true)||!getstr(b,p,s.friendly,63)||p>=b.size())return false;size_t n=b[p++];if(n==0||n>MAX_ENTITIES)return false;std::set<std::string> ids;for(size_t i=0;i<n;i++){Field f;if(!getstr(b,p,f.id,31)||!valid_id(f.id)||!ids.insert(f.id).second||!getstr(b,p,f.name,63)||!getstr(b,p,f.unit,16)||!getstr(b,p,f.cls,24)||b.size()-p<5)return false;f.decimals=b[p++];if(f.decimals>7)return false;uint32_t bits=get32(b.data()+p);p+=4;std::memcpy(&f.value,&bits,4);if(!std::isfinite(f.value))f.value=std::numeric_limits<float>::quiet_NaN();s.fields.push_back(std::move(f));}if(p!=b.size())return false;out=std::move(s);return true;}
// v1–v4 share this authenticated, fixed-size little-endian wire header.
// Do not change field sizes without a protocol version bump.
struct Header {Mac mac{};uint32_t boot=0,seq=0;uint8_t index=0,count=0,version=1;};
inline Bytes header(const Header &h){Bytes b{0x4c,h.version};b.insert(b.end(),h.mac.begin(),h.mac.end());put32(b,h.boot);put32(b,h.seq);b.push_back(h.index);b.push_back(h.count);return b;}
inline bool parse_header(const Bytes &b,Header &h){if(b.size()<=HEADER+TAG_SIZE||b.size()>HEADER+TAG_SIZE+CHUNK||b[0]!=0x4c||(b[1]<1||b[1]>4))return false;h.version=b[1];std::copy_n(b.begin()+2,6,h.mac.begin());h.boot=get32(b.data()+8);h.seq=get32(b.data()+12);h.index=b[16];h.count=b[17];size_t len=b.size()-HEADER-TAG_SIZE;return h.boot&&h.seq&&h.count&&h.count<=MAX_CHUNKS&&h.index<h.count&&(h.index+1==h.count||len==CHUNK);}
// GCM nonce uniqueness depends on a durably reserved boot epoch and a non-wrapping sequence.
// A retransmission must retain the identical header and plaintext.
inline std::array<uint8_t,12> nonce(const Header &h){std::array<uint8_t,12> n{};for(unsigned i=0;i<4;i++){n[i]=uint8_t(h.boot>>(i*8));n[4+i]=uint8_t(h.seq>>(i*8));}n[8]=h.index;n[9]=h.mac[3];n[10]=h.mac[4];n[11]=h.mac[5];return n;}
// Authenticate each fragment before buffering it. Each reassembly context deliberately binds one MAC; the gateway owns one context per peer.
// A completed sequence cannot be applied twice; the gateway additionally persists its watermark.
struct Assembly {Mac mac{};bool bound=false;uint32_t boot=0,seq=0,last=0;uint8_t count=0;bool finished=false;std::array<Bytes,MAX_CHUNKS> chunks;uint16_t mask=0;
 bool accept(const Header &h,const Bytes &plain,uint32_t now,Bytes &out){if(h.count==0||h.count>MAX_CHUNKS||h.index>=h.count||plain.empty()||plain.size()>CHUNK)return false;if(bound&&mac!=h.mac)return false;if(!bound){mac=h.mac;bound=true;}if(h.boot<boot||(h.boot==boot&&h.seq<seq))return false;if(h.boot!=boot||h.seq!=seq||(!finished&&uint32_t(now-last)>30000u)){boot=h.boot;seq=h.seq;count=h.count;mask=0;finished=false;for(auto &c:chunks)c.clear();last=now;}if(finished||count!=h.count||uint32_t(now-last)>30000)return false;uint16_t bit=uint16_t(1u<<h.index);if(mask&bit)return false;chunks[h.index]=plain;mask|=bit;if(mask!=uint16_t((1u<<count)-1))return false;out.clear();for(unsigned i=0;i<count;i++)out.insert(out.end(),chunks[i].begin(),chunks[i].end());finished=true;return true;}
};
}
