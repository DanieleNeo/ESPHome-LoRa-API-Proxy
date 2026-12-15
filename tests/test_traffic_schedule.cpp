#include "../components/lora_api_wire/traffic_schedule.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace esphome::lora_api_wire;
int main(){
 unsigned distinct=0;uint64_t total=0;
 for(uint32_t seq=1;seq<=1000;++seq){std::set<uint32_t> offsets;for(unsigned i=0;i<8;++i){Mac mac{1,2,3,4,5,uint8_t(i)};auto d=telemetry_spacing(180000,mac,7,seq);assert(d>=180000&&d<=185000);offsets.insert(d);total+=d-180000;for(unsigned sf=7;sf<=11;++sf){Phy phy;phy.sf=sf;auto w=std::max<uint32_t>(250u,std::min<uint32_t>(2000u,phy_airtime_ms(194,phy)));assert(snapshot_retry_spacing(mac,7,seq,1,phy,194)<=w);}}if(offsets.size()==8)++distinct;}
 assert(distinct>970);assert(telemetry_spacing(60000,Mac{},1,1)<=63000);assert(telemetry_spacing(0,Mac{},1,1)==0);
 const uint32_t now=UINT32_MAX-1000u;const auto due=now+telemetry_spacing(60000,Mac{},1,1);assert(int32_t(now-due)<0);assert(int32_t(due-due)==0);
 unsigned next=0;std::array<unsigned,8> served{};for(unsigned i=0;i<800;++i){auto chosen=next;for(unsigned idle=0;idle<(i%17);++idle)assert(next==chosen);++served[chosen];next=peer_after(chosen,8);}for(auto n:served)assert(n==100);
 std::cout<<"PASS: 8000 node-period offsets, "<<distinct<<"/1000 rounds distinct; mean added delay "<<total/8000<<" ms; PHY retry bounds, rollover, service cursor\n";
}
