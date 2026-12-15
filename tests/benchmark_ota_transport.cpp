#include "../components/lora_api_wire/channel.h"
#include <iostream>
using namespace esphome::lora_api_wire;
int main(){for(int sf=7;sf<=10;++sf){Phy p{};p.sf=sf;auto gw=8192ull*phy_airtime_ms(183,p)+1026ull*phy_airtime_ms(55,p)+2ull*phy_airtime_ms(151,p);auto node=1026ull*phy_airtime_ms(64,p);std::cout<<sf<<","<<gw<<","<<node<<","<<gw/3600000.0/0.008<<","<<gw/3600000.0/0.08<<"\n";}}
