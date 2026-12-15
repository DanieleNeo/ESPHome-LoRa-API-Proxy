#pragma once
#include "../lora_api_wire/channel.h"
#include <cstdio>
#include <algorithm>
#include <cmath>
#include <string>
namespace esphome::lora_api_gateway {
// On-demand, fixed-PHY bidirectional link survey. No autonomous RF changes.
struct LinkSurvey {
  static constexpr unsigned PROBES=5;
  static constexpr uint32_t SPACING_MS=5000, DEADLINE_MS=120000;
  enum class Status { Idle, Running, Complete, Cancelled, Interrupted, Budget };
  Status status=Status::Idle;
  lora_api_wire::Phy phy{};
  uint32_t started=0, due=0, finished=0;
  unsigned attempted=0, dispatched=0, confirmed=0, tx=0, first=0, paired=0;
  float up_rssi=0,up_snr=0,down_rssi=0,down_snr=0;
  float min_up_snr=INFINITY,min_down_snr=INFINITY;
  bool pending=false;
  static constexpr int UNKNOWN_POWER=127;
  int gateway_power=UNKNOWN_POWER,node_power=UNKNOWN_POWER;
  bool power_consistent=true;
  void observe_power(int gateway,int node){
    if(gateway!=gateway_power||node<-3||node>22)power_consistent=false;
    if(node_power==UNKNOWN_POWER)node_power=node;else if(node_power!=node)power_consistent=false;
  }
  bool running()const{return status==Status::Running;}
  void start(uint32_t now,const lora_api_wire::Phy &p,int power=UNKNOWN_POWER){*this={};status=Status::Running;phy=p;gateway_power=power;started=due=now;}
  bool ready(uint32_t now)const{return running()&&!pending&&attempted<PROBES&&int32_t(now-due)>=0;}
  bool expired(uint32_t now)const{return running()&&uint32_t(now-started)>=DEADLINE_MS;}
  void begin(){++attempted;pending=true;}
  void sent(bool initial){if(running()&&pending){++tx;if(initial)++dispatched;}}
  void stop(Status reason,uint32_t now){if(!running())return;status=reason;finished=now;pending=false;}
  void resolve(uint32_t now,bool ok,unsigned attempts,float ur=NAN,float us=NAN,float dr=NAN,float ds=NAN){
    if(!running()||!pending)return;
    if(ok){++confirmed;if(attempts==1){++first;if(std::isfinite(ur)&&std::isfinite(us)&&std::isfinite(dr)&&std::isfinite(ds)){++paired;min_up_snr=std::min(min_up_snr,us);min_down_snr=std::min(min_down_snr,ds);up_rssi+=ur;up_snr+=us;down_rssi+=dr;down_snr+=ds;}}}
    pending=false;due=now+SPACING_MS;if(attempted==PROBES)stop(Status::Complete,now);
  }
  std::string report()const{
    const char *names[]={"Idle","Running","Complete","Cancelled","Interrupted","Budget exhausted"};
    if(status==Status::Idle)return names[0];
    char buf[245];
    int n=std::snprintf(buf,sizeof(buf),"%s; %u kHz SF%u BW%.2f CR4/%u P%u; confirmed %u/%u sent (%u planned); TX %u; first %u; paired %u",names[unsigned(status)],unsigned(phy.khz),unsigned(phy.sf),double(phy.bw),unsigned(phy.cr),unsigned(phy.preamble),confirmed,dispatched,PROBES,tx,first,paired);
    if(paired&&n>0&&size_t(n)<sizeof(buf))std::snprintf(buf+n,sizeof(buf)-size_t(n),"; UP %.1f dBm %.1f dB; DOWN %.1f dBm %.1f dB",double(up_rssi/paired),double(up_snr/paired),double(down_rssi/paired),double(down_snr/paired));
    return buf;
  }
};
}
