#include "../components/lora_api_gateway/link_quality.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_gateway;
int main(){
 using Q=LinkQuality;using S=LinkSurvey;
 S s;auto p=s.phy;p.sf=9;
 assert(Q::evaluate(s,0,p,true).status==Q::Status::Missing);
 s.start(UINT32_MAX-10000,p);assert(Q::evaluate(s,0,p,true).status==Q::Status::Running);
 for(unsigned i=0;i<5;++i){s.begin();s.sent(true);if(i==2){s.sent(false);s.resolve(i,true,2,-80,20,-80,20);}else s.resolve(i,true,1,-90,float(i)-5,-95,float(i)-8);}
 auto q=Q::evaluate(s,5,p,true);assert(q.status==Q::Status::Valid&&q.first==4&&q.confirmed==5&&q.paired==4&&q.retries==1);
 assert(q.up_margin==7.5f&&q.down_margin==4.5f&&q.asymmetry==3);
 assert(std::abs(q.lower95-.375535f)<.00001&&std::abs(q.confirmed95-.565518f)<.00001);
 assert(q.report().size()<255);
 assert(Q::evaluate(s,5,p,false).status==Q::Status::Offline);
 auto other=p;other.sf=8;assert(Q::evaluate(s,5,other,true).status==Q::Status::DifferentPhy);
 assert(Q::evaluate(s,s.finished+Q::TTL_MS,p,true).status==Q::Status::Stale);
 s.start(0,p);s.begin();s.stop(S::Status::Budget,1);assert(Q::evaluate(s,2,p,true).status==Q::Status::Incomplete);
 s.start(0,p);for(unsigned i=0;i<5;++i){s.begin();s.sent(true);s.resolve(i,false,1);}q=Q::evaluate(s,10,p,true);assert(q.status==Q::Status::Valid&&q.paired==0&&std::isnan(q.up_margin)&&q.lower95==0);
 s.start(0,p);for(unsigned i=0;i<5;++i){s.begin();s.sent(true);s.resolve(i,true,1,NAN,4,-90,3);}q=Q::evaluate(s,10,p,true);assert(q.first==5&&q.paired==0&&std::isnan(q.down_margin));
 s.finished=UINT32_MAX-500;assert(Q::evaluate(s,100,p,true).status==Q::Status::Valid);assert(Q::evaluate(s,s.finished+Q::TTL_MS,p,true).status==Q::Status::Stale);
 for(unsigned sf=6;sf<=12;++sf)assert(Q::typical_snr(sf)==10-2.5f*sf);
 for(unsigned n=1;n<=100;++n)for(unsigned k=0;k<=n;++k){auto w=Q::wilson(k,n);assert(w>=0&&w<=float(k)/n+.000001);if(k)assert(w>=Q::wilson(k-1,n));}
 std::cout<<"PASS: quality evidence, directional minima, retry accounting, Wilson bounds, unknown samples, PHY, expiry and rollover\n";
}
