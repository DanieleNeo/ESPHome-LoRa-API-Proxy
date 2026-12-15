#include "../components/lora_api_gateway/power_recommendation.h"
#include "../components/lora_api_wire/control.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_gateway;
using namespace esphome::lora_api_wire;
int main(){
 LinkSurvey s;Phy p{};p.sf=9;s.start(100,p,10);
 for(unsigned i=0;i<5;++i){s.begin();s.sent(true);s.observe_power(10,12);s.resolve(100+i*6000,true,1,-90,2,-95,-1);}
 auto q=LinkQuality::evaluate(s,25000,p,true);auto r=PowerRecommendation::evaluate(s,q,12,10,false);assert(r.node_target==10&&r.gateway_target==8);
 assert(PowerRecommendation::evaluate(s,q,11,10,false).node_target==127);assert(PowerRecommendation::evaluate(s,q,12,9,false).node_target==127);assert(PowerRecommendation::evaluate(s,q,12,10,true).node_target==127);
 q.down_margin=9;assert(PowerRecommendation::evaluate(s,q,12,10,false).gateway_target==127);q.up_margin=9;assert(PowerRecommendation::evaluate(s,q,12,10,false).node_target==127);
 s.observe_power(10,11);assert(LinkQuality::evaluate(s,25000,p,true).status==LinkQuality::Status::DifferentPower);
 PowerTrial t;uint32_t now=0xfffffff0;assert(t.eligible(now,10,8,14));assert(!t.eligible(now,10,7,14));assert(!t.eligible(now,10,11,14));assert(!t.eligible(now,-2,-4,14));t.begin(now,10);assert(!t.eligible(now+1,8,6,14));assert(!t.expired(now+179999)&&t.expired(now+180000));t.finish();assert(!t.eligible(now+299999,10,8,14)&&t.eligible(now+300000,10,8,14));
 Control c;c.epoch=1;c.op=Operation::PowerTrial;c.value=8;Control d;assert(decode_control(encode_control(c),d)&&d.op==c.op&&d.value==8);c.sequence=5;assert(!decode_control(encode_control(c),d));c.sequence=0;c.value=23;assert(!decode_control(encode_control(c),d));
 Receipt a;a.epoch=1;a.sequence=1;a.immediate=a.airtime=true;a.power_trial_capable=true;a.power_trial_active=true;Receipt b;assert(encode_receipt(a).size()==46&&decode_receipt(encode_receipt(a),b)&&b.power_trial_capable&&b.power_trial_active);a.power_trial_capable=false;assert(!decode_receipt(encode_receipt(a),b));
 std::cout<<"PASS: power evidence, directional margin, lease bounds, cooldown, rollover and authenticated receipt flags\n";
}
