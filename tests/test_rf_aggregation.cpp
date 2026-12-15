#include "../components/lora_api_gateway/rf_aggregation.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using esphome::lora_api_gateway::RfAggregation;
namespace p=esphome::lora_api_gateway::protocol;
static RfAggregation::Bins bins(uint8_t raw,uint8_t busy){RfAggregation::Bins b{};for(unsigned i=0;i<40;i+=4){b[i]=raw;b[i+1]=raw-2;b[i+2]=raw+2;b[i+3]=busy;}return b;}
int main(){RfAggregation a;auto low=bins(220,0),high=bins(180,100);assert(a.calculate(0).mask==0);assert(a.add(0,low,0));for(unsigned i=1;i<=5;++i)assert(a.add(1,high,i));auto r=a.calculate(5);assert(r.mask==3&&r.reports==5&&r.counts[0]==1&&r.counts[1]==4);assert(r.channels[0].mean==186&&r.channels[0].peak==178&&r.channels[0].busy==50&&r.channels[0].worst==100);assert(a.calculate(5,1).channels[0].mean==220);assert(RfAggregation::report(r,3,1).find("mask=003;registered=03;online=01;n=5;counts=140000000;")!=std::string::npos);assert(RfAggregation::report(r,3,1).size()<255);
 auto bad=high;bad[3]=101;assert(!a.add(2,bad,5)&&!a.add(9,low,5));assert(a.add(8,low,5));assert(!a.add(8,high,6));assert(a.add(8,high,30005));assert(a.calculate(30005).mask==259);a.clear(1);assert(a.calculate(30005).mask==257);a.expire(900000);assert(a.calculate(900000).mask==256);a.expire(930005);assert(a.calculate(930005).mask==0);assert(RfAggregation::report(a.calculate(930005),1,0).back()==';');
 RfAggregation wrap;assert(wrap.add(7,high,UINT32_MAX-100));assert(wrap.calculate(100).mask==128);assert(wrap.expire(899899));assert(!wrap.calculate(899899).mask);assert(!wrap.calculate(UINT32_MAX-1).mask); // expired observations never resurrect
 RfAggregation full;for(unsigned i=0;i<9;++i)for(unsigned j=0;j<4;++j)assert(full.add(i,bins(200,50),j*30000));auto f=full.calculate(90000);assert(f.mask==511&&f.reports==36&&f.channels[9].busy==50);std::cout<<"PASS: bounded 9-source history, equal source weight, power-domain mean, worst occupancy, masks, local throttle, expiry and rollover; bytes="<<sizeof(RfAggregation)<<"\n";
 p::Node n;n.bidirectional=n.immediate=n.survey_available=true;auto es=p::entities(n);auto info=p::rf_network_info();assert(std::any_of(es.begin(),es.end(),[&](const auto&m){return m.type==info.type&&m.data==info.data;}));auto ss=p::states(n);auto st=p::rf_network_state(n);assert(std::any_of(ss.begin(),ss.end(),[&](const auto&m){return m.type==st.type&&m.data==st.data;}));std::cout<<"PASS: native diagnostic aggregate discovery and initial state\n";
}
