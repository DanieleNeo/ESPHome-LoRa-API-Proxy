#pragma once
#include "link_survey.h"
#include <algorithm>
namespace esphome::lora_api_gateway {
// Descriptive evidence only. A short round-trip survey is not an estimate of
// independent directional PDR and cannot authorize an RF change.
struct LinkQuality {
  static constexpr uint32_t TTL_MS=900000;
  enum class Status { Missing, Running, Incomplete, Offline, DifferentPhy, Stale, Valid, DifferentPower };
  Status status=Status::Missing;
  unsigned sent=0, confirmed=0, first=0, paired=0, retries=0;
  float lower95=NAN, confirmed95=NAN, up_margin=NAN, down_margin=NAN, asymmetry=NAN;
  static float typical_snr(unsigned sf){return sf>=6&&sf<=12?float(10-2.5*sf):NAN;}
  // Two-sided 95% Wilson interval lower endpoint; assumes independent Bernoulli trials.
  static float wilson(unsigned k,unsigned n){
    if(!n||k>n)return NAN;
    constexpr double z=1.959963984540054, z2=z*z;
    const double p=double(k)/n;
    return float(std::max(0.0,(p+z2/(2*n)-z*std::sqrt((p*(1-p)+z2/(4*n))/n))/(1+z2/n)));
  }
  static LinkQuality evaluate(const LinkSurvey &s,uint32_t now,const lora_api_wire::Phy &phy,bool online){
    LinkQuality q;
    if(!online){q.status=Status::Offline;return q;}
    if(s.status==LinkSurvey::Status::Idle)return q;
    if(s.running()){q.status=Status::Running;return q;}
    if(s.status!=LinkSurvey::Status::Complete||s.dispatched!=LinkSurvey::PROBES||s.attempted!=LinkSurvey::PROBES||s.first>s.confirmed||s.confirmed>s.dispatched||s.paired>s.first||s.tx<s.dispatched){q.status=Status::Incomplete;return q;}
    if(!s.power_consistent){q.status=Status::DifferentPower;return q;}
    if(s.phy!=phy){q.status=Status::DifferentPhy;return q;}
    if(uint32_t(now-s.finished)>=TTL_MS){q.status=Status::Stale;return q;}
    q.status=Status::Valid;q.sent=s.dispatched;q.confirmed=s.confirmed;q.first=s.first;q.paired=s.paired;q.retries=s.tx-s.dispatched;
    q.lower95=wilson(q.first,q.sent);q.confirmed95=wilson(q.confirmed,q.sent);
    if(q.paired){const float threshold=typical_snr(phy.sf);q.up_margin=s.min_up_snr-threshold;q.down_margin=s.min_down_snr-threshold;q.asymmetry=std::abs(s.up_snr-s.down_snr)/q.paired;}
    return q;
  }
  std::string report()const{
    const char *names[]={"No evidence","Survey running","Incomplete survey","Offline","PHY changed","Evidence expired","Valid; preliminary","TX power changed"};
    if(status!=Status::Valid)return names[unsigned(status)];
    char b[245];int n=std::snprintf(b,sizeof(b),"%s; first=%u/%u; confirmed=%u/%u; retries=%u; paired=%u; Wilson95low first=%.1f%% final=%.1f%%",names[unsigned(status)],first,sent,confirmed,sent,retries,paired,double(100*lower95),double(100*confirmed95));
    if(paired&&n>0&&size_t(n)<sizeof(b))std::snprintf(b+n,sizeof(b)-size_t(n),"; min margin UP/DOWN %.1f/%.1f dB; mean SNR asym %.1f dB",double(up_margin),double(down_margin),double(asymmetry));
    return b;
  }
};
}
