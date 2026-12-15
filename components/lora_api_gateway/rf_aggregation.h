#pragma once
#include "../lora_api_wire/channel.h"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
namespace esphome::lora_api_gateway {
// Only the canonical ten-centre, 58.6 kHz / eight-sample / -95 dBm profile.
// A source is a stable registry slot; slot 8 is the local gateway monitor.
class RfAggregation {
 public:
  static constexpr unsigned REMOTE=8, LOCAL=8, SOURCES=9, DEPTH=4;
  static constexpr uint32_t TTL_MS=900000, LOCAL_INTERVAL_MS=30000;
  using Bins=std::array<uint8_t,40>;
  struct Observation { Bins bins{}; uint32_t at=0; bool valid=false; };
  struct Channel { uint8_t mean=0,peak=0,busy=0,worst=0; };
  struct Result {
    uint16_t mask=0; unsigned reports=0;
    std::array<uint8_t,SOURCES> counts{};
    std::array<Channel,10> channels{};
  };
  static bool valid(const Bins &b){for(unsigned i=0;i<40;i+=4)if(b[i+1]>b[i]||b[i+1]>b[i+2]||b[i+3]>100)return false;return true;}
  bool add(unsigned slot,const Bins &b,uint32_t now){
    if(slot>=SOURCES||!valid(b))return false;
    auto &s=sources_[slot];
    if(slot==LOCAL&&s.has_last&&uint32_t(now-s.last)<LOCAL_INTERVAL_MS)return false;
    s.ring[s.next]={b,now,true};s.next=(s.next+1)%DEPTH;s.last=now;s.has_last=true;dirty_=true;return true;
  }
  void clear(unsigned slot){if(slot<SOURCES){sources_[slot]={};dirty_=true;}}
  bool expire(uint32_t now){bool changed=false;for(auto &s:sources_)for(auto &o:s.ring)if(o.valid&&uint32_t(now-o.at)>=TTL_MS){o.valid=false;changed=true;}dirty_|=changed;return changed;}
  bool dirty()const{return dirty_;}
  void clean(){dirty_=false;}
  Result calculate(uint32_t now,uint16_t eligible=0x1ff)const{
    Result r;std::array<double,10> power{},busy{};unsigned sources=0;
    for(unsigned s=0;s<SOURCES;++s){if(!(eligible&(1u<<s)))continue;unsigned count=0;std::array<double,10> p{},b{};std::array<uint8_t,10> peak{};peak.fill(255);
      for(const auto &o:sources_[s].ring)if(o.valid&&uint32_t(now-o.at)<TTL_MS){++count;for(unsigned i=0;i<10;++i){p[i]+=std::pow(10.0,-double(o.bins[i*4])/20.0);peak[i]=std::min(peak[i],o.bins[i*4+1]);b[i]+=o.bins[i*4+3];}}
      if(!count)continue;
      ++sources;r.mask|=1u<<s;r.counts[s]=count;r.reports+=count;
      for(unsigned i=0;i<10;++i){power[i]+=p[i]/count;busy[i]+=b[i]/count;auto &c=r.channels[i];c.peak=sources==1?peak[i]:std::min(c.peak,peak[i]);c.worst=std::max(c.worst,uint8_t(std::lround(b[i]/count)));}
    }
    if(sources)for(unsigned i=0;i<10;++i){r.channels[i].mean=uint8_t(std::clamp<long>(std::lround(-20*std::log10(power[i]/sources)),0,255));r.channels[i].busy=uint8_t(std::lround(busy[i]/sources));}
    return r;
  }
  static std::string report(const Result &r,uint16_t registered,uint16_t online){
    char h[80];std::snprintf(h,sizeof(h),"v1;mask=%03x;registered=%02x;online=%02x;n=%u;counts=",unsigned(r.mask),unsigned(registered),unsigned(online),r.reports);
    std::string out=h;for(auto c:r.counts)out+=char('0'+c);out+=';';
    if(r.mask){const char *hex="0123456789abcdef";for(const auto &c:r.channels)for(auto x:{c.mean,c.peak,c.busy,c.worst}){out+=hex[x>>4];out+=hex[x&15];}}
    return out;
  }
 private:
  struct Source{std::array<Observation,DEPTH> ring{};unsigned next=0;uint32_t last=0;bool has_last=false;};
  std::array<Source,SOURCES> sources_{};bool dirty_=true;
};
}
