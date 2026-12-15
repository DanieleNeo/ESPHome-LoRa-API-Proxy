#include "../components/lora_api_gateway/link_survey.h"
#include <cassert>
#include <iostream>
using esphome::lora_api_gateway::LinkSurvey;
int main(){
 LinkSurvey s;assert(!s.running()&&s.report()=="Idle");s.start(UINT32_MAX-2000,{});assert(s.ready(UINT32_MAX-2000));s.begin();s.sent(true);s.resolve(UINT32_MAX-1000,true,1,-90,8,-95,6);assert(s.confirmed==1&&s.paired==1&&s.first==1&&s.dispatched==1);s.resolve(0,true,1,-10,0,-10,0);assert(s.confirmed==1);assert(!s.ready(3000)&&s.ready(4000));
 s.begin();s.sent(true);s.sent(false);s.resolve(4100,true,2,-80,9,-80,9);assert(s.confirmed==2&&s.paired==1&&s.tx==3&&s.dispatched==2);
 s.begin();s.sent(true);s.resolve(5000,false,1);s.begin();s.sent(true);s.resolve(6000,true,1,NAN,9,-90,9);s.begin();s.sent(true);s.resolve(7000,true,1,-92,10,-97,8);assert(s.status==LinkSurvey::Status::Complete&&s.confirmed==4&&s.first==3&&s.paired==2&&s.dispatched==5&&s.tx==6);assert(s.report().find("UP -91.0 dBm 9.0 dB; DOWN -96.0 dBm 7.0 dB")!=std::string::npos);assert(s.report().size()<255);
 s.start(0,{});s.begin();s.stop(LinkSurvey::Status::Budget,1);assert(s.dispatched==0&&s.report().find("0/0 sent")!=std::string::npos);s.start(UINT32_MAX-1000,{});assert(!s.expired(118998)&&s.expired(119000));s.stop(LinkSurvey::Status::Cancelled,119000);assert(!s.ready(130000));std::cout<<"PASS: link survey accounting, duplicate resolution, retry exclusion, invalid RSSI, budget, cancellation and rollover\n";
}
