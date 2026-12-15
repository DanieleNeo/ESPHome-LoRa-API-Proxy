#include "../components/lora_api_gateway/adaptive_network.h"
#include <cassert>
#include <iostream>
using esphome::lora_api_gateway::AdaptiveNetworkTrial;
int main(){AdaptiveNetworkTrial t;t.active=true;t.members=3;t.gateway_power=10;t.node_power[0]=8;t.node_power[1]=9;
 assert(t.accept(0,1,true,-90,-4,-93,-4,10,8,8));
 assert(!t.accept(0,2,true,-90,-4,-93,-4,10,8,8));assert(!t.accept(0,1,false,-90,-4,-93,-4,10,8,8));
 assert(!t.accept(0,1,true,-90,-4,-93,-4.01,10,8,8));assert(!t.accept(0,1,true,-90,NAN,-93,-4,10,8,8));
 assert(!t.accept(0,1,true,-90,-4,-93,-4,10,9,8));assert(!t.accept(0,1,true,-90,-4,-93,-4,9,8,8));
 assert(!t.accept(2,1,true,-90,-4,-93,-4,10,8,8));assert(!t.accept(9,1,true,-90,-4,-93,-4,10,8,8));
 const uint32_t started=UINT32_MAX-100;using esphome::lora_api_gateway::migration_time_available;
 assert(migration_time_available(200,started,120000,30000));assert(!migration_time_available(started+90000,started,120000,30000));assert(!migration_time_available(200,started,30000,30000));
 std::cout<<"PASS: coordinated acceptance gate, margin boundary, retry, power, membership and wrap-safe lease reserve\n";
}
