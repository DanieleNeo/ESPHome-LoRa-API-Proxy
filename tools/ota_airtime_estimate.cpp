// Optimistic data-only radio cost; not the OTA protocol or a legal duty-cycle determination.
// Build from repository root: g++ -std=c++17 -O2 tools/ota_airtime_estimate.cpp -o /tmp/lap-ota-estimate
#include "../components/lora_api_wire/wire.h"
#include "../components/lora_api_wire/channel.h"
#include <iostream>
#include <iomanip>
using namespace esphome::lora_api_wire;
int main(){
  constexpr size_t image_bytes=1024u*1024u;
  std::cout<<"SF,frames,full_frame_ms,data_tx_ms,data_tx_hours,at_1pct_equivalent_hours\n";
  for(unsigned sf:{7,8,9,10}){
    const Phy p{868300,125,uint8_t(sf),5,8};
    size_t left=image_bytes;uint64_t total=0;unsigned frames=0;
    while(left){const auto n=std::min(left,CHUNK);total+=phy_airtime_ms(n+HEADER+TAG_SIZE,p);left-=n;++frames;}
    std::cout<<sf<<','<<frames<<','<<phy_airtime_ms(194,p)<<','<<total<<','<<std::fixed<<std::setprecision(3)<<double(total)/3600000<<','<<double(total)/36000<<'\n';
  }
}
