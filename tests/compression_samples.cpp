// Synthetic states, serialized by the actual production codec. No RF captures.
#include "../components/lora_api_wire/delta.h"
#ifdef ADAPTIVE_BENCHMARK
#include "../components/lora_api_wire/compression.h"
#endif
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace esphome::lora_api_wire;
void emit(const char* name,const Bytes &b){std::cout<<name<<' ';for(auto c:b)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(c);std::cout<<std::dec;
#ifdef ADAPTIVE_BENCHMARK
 for(uint8_t sf:{7,9,10}){Phy phy{868300,125,sf,5,8};Bytes c=b;optimize_snapshot(c,phy);std::cout<<' '<<c.size()<<' '<<snapshot_airtime(b.size(),phy)<<' '<<snapshot_airtime(c.size(),phy);}
#endif
 std::cout<<'\n';}
int main(){
 Snapshot tracker{"loratracker866","LoRa Tracker",{{"altitude","Altitude","m","",1,93.2f},{"battery_voltage","Battery voltage","V","voltage",2,4.12f},{"course","Course","deg","",1,132.5f},{"hdop","HDOP","","",2,0.87f},{"latitude","Latitude","deg","",6,41.96f},{"longitude","Longitude","deg","",6,12.8f},{"satellites","Satellites","","",0,9},{"speed","Speed","km/h","speed",1,15.2f}}};tracker.extended=true;
 Bytes b;assert(encode_modern(tracker,b));emit("tracker_descriptor",b);assert(encode_values(tracker,b));emit("tracker_full",b);
 auto current=tracker;current.fields[1].value=3.98f;uint32_t mask;assert(encode_delta(tracker,current,42,b,mask));emit("battery_delta",b);
 current.fields[4].value=41.9602f;current.fields[5].value=12.8001f;assert(encode_delta(tracker,current,42,b,mask));emit("gps_battery_delta",b);
 Snapshot many{"node","Node",{}};many.extended=true;
 uint32_t rng=12345;
 for(int i=0;i<32;++i){auto n=std::to_string(i);rng=1664525u*rng+1013904223u;float v=10.0f+float(rng%100000)/10000;many.fields.emplace_back("t"+n,"Temp "+n,"C","temperature",2,v);}
 assert(encode_modern(many,b));emit("32_descriptor",b);assert(encode_values(many,b));emit("32_full_varied",b);
 for(auto &f:many.fields)f.value=20.0f;
 assert(encode_values(many,b));emit("32_full_equal",b);
}
