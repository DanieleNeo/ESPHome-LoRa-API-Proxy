#include "../components/lora_api_gateway/channel_recommendation.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_gateway;
using namespace esphome::lora_api_wire;
using R=ChannelRecommendation;using S=R::Status;
int main(){
 Phy p{868300,125,9,5,8};std::array<LinkQuality,8> links{};RfAggregation::Result rf;rf.mask=0x103;
 for(auto &l:links){l.status=LinkQuality::Status::Valid;l.sent=l.first=l.confirmed=l.paired=5;l.up_margin=15;l.down_margin=12;}
 for(auto &c:rf.channels){c={200,180,0,0};}rf.channels[4].busy=40;rf.channels[4].worst=75;
 auto eval=[&](uint16_t members=3,uint16_t online=3,bool busy=false){return R::evaluate(p,members,online,busy,rf,links,[](const Phy &q){return q.valid();});};
 auto r=eval();assert(r.channel_status==S::Trial&&r.channel.khz==868150&&r.current_rf.worst==75&&r.candidate_rf.worst==0);assert(r.phy_status==S::Trial&&r.modulation.sf==8&&r.modulation.khz==p.khz&&r.predicted_margin==9.5f&&r.candidate_ms<r.current_ms);assert(r.report().size()<=255);std::cout<<"PASS: covered alternate channel and one-step SF trial; "<<r.report()<<'\n';
 assert(eval(3,1).channel_status==S::Offline&&eval(0,0).phy_status==S::NoMembers&&eval(3,3,true).phy_status==S::Busy);
 rf.mask=3;assert(eval().channel_status==S::MissingRF&&eval().phy_status==S::Trial);rf.mask=0x103;
 auto q=p;q.khz=869525;assert(!R::occupancy(rf,q).covered);q.khz=868100;assert(!R::occupancy(rf,q).covered);q.khz=868300;q.bw=500;assert(!R::occupancy(rf,q).covered);q.bw=125;assert(R::occupancy(rf,q).covered);
 links[1].status=LinkQuality::Status::Stale;assert(eval().phy_status==S::MissingLink&&eval().channel_status==S::MissingLink);links[1].status=LinkQuality::Status::Valid;
 links[1].first=4;assert(eval().phy_status==S::WeakEvidence&&eval().channel_status==S::WeakEvidence);links[1].first=5;
 links[1].down_margin=8;assert(eval().phy_status==S::Hold);links[1].down_margin=12;
 links[1].down_margin=NAN;assert(eval().phy_status==S::WeakEvidence);links[1].down_margin=12;
 auto denied=R::evaluate(p,3,3,false,rf,links,[&](const Phy &x){return x==p;});assert(denied.channel_status==S::Hold&&denied.phy_status==S::Hold);
 auto scan=R::evaluate(p,3,3,false,rf,links,[](const Phy &x){return scan_phy_allowed(x,ALL_CHANNELS,4);});assert(scan.phy_status==S::Hold&&scan.channel_status==S::Trial);
 rf.channels[4].worst=24;rf.channels[4].busy=12;assert(eval().channel_status==S::Hold);
 p.sf=0;assert(eval().phy_status==S::InvalidProfile);
 std::cout<<"PASS: offline, busy, missing/stale/weak evidence, band gaps, policy filter, hysteresis and invalid PHY\n";
}
