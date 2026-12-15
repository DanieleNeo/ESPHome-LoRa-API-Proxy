#pragma once
#include "link_quality.h"
#include "../lora_api_wire/power_trial.h"
namespace esphome::lora_api_gateway {
struct PowerRecommendation {
 static constexpr float RESERVE=8.0f;
 int node_target=LinkSurvey::UNKNOWN_POWER, gateway_target=LinkSurvey::UNKNOWN_POWER;
 static PowerRecommendation evaluate(const LinkSurvey &s,const LinkQuality &q,int node,int gateway,bool trial_active){
  PowerRecommendation r;
  if(trial_active||!s.power_consistent||s.node_power!=node||s.gateway_power!=gateway||node<-3||node>22||gateway<-3||gateway>22||q.status!=LinkQuality::Status::Valid||q.sent!=LinkSurvey::PROBES||q.first!=q.sent||q.confirmed!=q.sent||q.paired!=q.sent||q.retries)return r;
  if(std::isfinite(q.up_margin)&&node>=-1&&q.up_margin-2>=RESERVE)r.node_target=node-2;
  if(std::isfinite(q.down_margin)&&gateway>=-1&&q.down_margin-2>=RESERVE)r.gateway_target=gateway-2;
  return r;
 }
};
}
