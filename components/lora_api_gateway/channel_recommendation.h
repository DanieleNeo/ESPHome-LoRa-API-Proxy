#pragma once
#include "link_quality.h"
#include "rf_aggregation.h"
namespace esphome::lora_api_gateway {
// Diagnostic proposals only. Neither proposal is an authorization to retune.
struct ChannelRecommendation {
  using Phy=lora_api_wire::Phy;
  enum class Status { Hold, NoMembers, Offline, Busy, InvalidProfile, MissingRF, Uncovered, MissingLink, WeakEvidence, Trial };
  struct Occupancy { bool covered=false; unsigned worst=0,mean=0; };
  Status channel_status=Status::Hold, phy_status=Status::Hold;
  Phy channel{}, modulation{};
  Occupancy current_rf{}, candidate_rf{};
  unsigned current_ms=0,candidate_ms=0;
  float predicted_margin=NAN;
  // Nominal 58.6 kHz passbands must continuously cover the proposed LoRa
  // bandwidth. This is a conservative screening heuristic, not a spectral
  // integration or a measurement at the LoRa receiver bandwidth.
  static Occupancy occupancy(const RfAggregation::Result &rf,const Phy &p){
    Occupancy r; if(!rf.mask||!std::isfinite(p.bw)||p.bw<=0)return r;
    const double lo=p.khz-p.bw/2.0,hi=p.khz+p.bw/2.0;
    double cursor=lo;
    for(unsigned i=0;i<lora_api_wire::OPERATING_CHANNELS.size();++i){
      const double center=lora_api_wire::OPERATING_CHANNELS[i],a=center-29.3,b=center+29.3;
      if(b<=lo||a>=hi)continue;
      if(a>cursor)return r;
      cursor=std::max(cursor,b);r.worst=std::max(r.worst,unsigned(rf.channels[i].worst));r.mean=std::max(r.mean,unsigned(rf.channels[i].busy));
    }
    r.covered=cursor>=hi;return r;
  }
  template<class Allowed> static ChannelRecommendation evaluate(const Phy &p,uint16_t members,uint16_t online,bool busy,const RfAggregation::Result &rf,const std::array<LinkQuality,8> &links,Allowed allowed){
    ChannelRecommendation r;r.channel=r.modulation=p;
    auto stop=[&](Status s){r.channel_status=r.phy_status=s;return r;};
    if(busy)return stop(Status::Busy);
    if(!members)return stop(Status::NoMembers);
    if((online&members)!=members)return stop(Status::Offline);
    if(!p.wire_valid()||!allowed(p))return stop(Status::InvalidProfile);
    r.current_ms=r.candidate_ms=lora_api_wire::phy_airtime_ms(194,p);
    const uint16_t required=members|0x100u;
    if((rf.mask&required)!=required)r.channel_status=Status::MissingRF;
    else if(!(r.current_rf=occupancy(rf,p)).covered)r.channel_status=Status::Uncovered;
    else {
      r.candidate_rf=r.current_rf;
      for(auto f:lora_api_wire::OPERATING_CHANNELS){
        auto q=p;q.khz=f;if(q==p||!allowed(q))continue;
        auto o=occupancy(rf,q);
        if(!o.covered||o.worst+25>r.current_rf.worst||o.mean>r.current_rf.mean)continue;
        if(r.channel_status!=Status::Trial||o.worst<r.candidate_rf.worst||(o.worst==r.candidate_rf.worst&&o.mean<r.candidate_rf.mean)){
          r.channel=q;r.candidate_rf=o;r.channel_status=Status::Trial;
        }
      }
    }
    float margin=INFINITY;
    for(unsigned i=0;i<links.size();++i)if(members&(1u<<i)){
      const auto &l=links[i];
      if(l.status!=LinkQuality::Status::Valid){r.phy_status=Status::MissingLink;if(r.channel_status==Status::Trial)r.channel_status=Status::MissingLink;return r;}
      if(l.sent!=LinkSurvey::PROBES||l.first!=l.sent||l.confirmed!=l.sent||l.paired!=l.sent||l.retries||!std::isfinite(l.up_margin)||!std::isfinite(l.down_margin)){
        r.phy_status=Status::WeakEvidence;if(r.channel_status==Status::Trial)r.channel_status=Status::WeakEvidence;return r;
      }
      margin=std::min({margin,l.up_margin,l.down_margin});
    }
    // Test only one SF step, same bandwidth, CR, preamble, centre and assumed
    // TX power. The 6 dB reserve is an engineering heuristic, not a guarantee.
    if(p.sf>6){auto q=p;--q.sf;
      const float predicted=margin-(LinkQuality::typical_snr(q.sf)-LinkQuality::typical_snr(p.sf));
      if(allowed(q)&&predicted>=6.0f&&lora_api_wire::phy_airtime_ms(194,q)<r.current_ms&&lora_api_wire::phy_airtime_ms(64,q)<lora_api_wire::phy_airtime_ms(64,p)){
        r.modulation=q;r.predicted_margin=predicted;r.candidate_ms=lora_api_wire::phy_airtime_ms(194,q);r.phy_status=Status::Trial;
      }
    }
    return r;
  }
  static const char *name(Status s){switch(s){case Status::Hold:return "hold";case Status::NoMembers:return "no members";case Status::Offline:return "offline member";case Status::Busy:return "radio transition";case Status::InvalidProfile:return "profile not allowed";case Status::MissingRF:return "missing RF sources";case Status::Uncovered:return "band not observed";case Status::MissingLink:return "missing link evidence";case Status::WeakEvidence:return "weak link evidence";case Status::Trial:return "trial only";}return "unknown";}
  std::string report()const{
    char a[110],b[110];
    if(channel_status==Status::Trial)std::snprintf(a,sizeof(a),"channel trial %u kHz; worst sampled %u->%u%%",unsigned(channel.khz),current_rf.worst,candidate_rf.worst);
    else std::snprintf(a,sizeof(a),"channel: %s",name(channel_status));
    if(phy_status==Status::Trial)std::snprintf(b,sizeof(b),"SF%u trial; est. margin %.1f dB; 194B %u->%u ms",unsigned(modulation.sf),double(predicted_margin),current_ms,candidate_ms);
    else std::snprintf(b,sizeof(b),"PHY: %s",name(phy_status));
    return std::string(a)+"; "+b+"; manual validation; separate trials";
  }
};
}
