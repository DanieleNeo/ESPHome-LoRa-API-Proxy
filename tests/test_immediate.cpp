#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Mac node{1,2,3,4,5,6},gw{7,8,9,10,11,12};
 Control ack{node,7,10,Operation::None,0}, command{node,7,0,Operation::Power,22}, parsed;
 assert(decode_control(encode_control(command),parsed)&&parsed.sequence==0&&parsed.value==22);
 command.op=Operation::None;assert(!decode_control(encode_control(command),parsed));command.op=Operation::Power;
 SessionGuard guard;using D=SessionGuard::Decision;Header h{gw,5,10,0,1,2};
 assert(guard.check(h,command,node,7,10)==D::Reject); // no session without fresh ACK
 assert(guard.check(h,ack,node,7,10)==D::New);h.seq=11;
 assert(guard.check(h,command,node,7,10)==D::New);
 assert(guard.check(h,command,node,7,10)==D::Duplicate);
 Header newer_ack{gw,5,12,0,1,2};ack.sequence=11;
 assert(guard.check(newer_ack,ack,node,7,11)==D::New);
 assert(guard.check(h,command,node,7,11)==D::Duplicate); // interleaved telemetry preserves cached command
 h.seq=9;assert(guard.check(h,command,node,7,11)==D::Reject);
 h.seq=13;assert(guard.check(h,command,node,8,11)==D::Reject); // node reboot
 h.boot=6;h.seq=1;assert(guard.check(h,command,node,7,11)==D::Reject);
 assert(guard.check(h,ack,node,7,11)==D::New); // gateway reboot with current snapshot ACK
 h.boot=5;h.seq=100;assert(guard.check(h,command,node,7,11)==D::Reject);
 Receipt r{gw,6,1,0,14,180,-90,11,true,22,22,1},out;
 auto raw=encode_receipt(r);assert(raw.size()==33&&decode_receipt(raw,out)&&out.immediate&&out.max_power==22&&out.hardware_max==22&&out.profile==1);
 r.max_power=10;assert(!decode_receipt(encode_receipt(r),out));r.power=10;r.immediate=false;
 assert(decode_receipt(encode_receipt(r),out)&&!out.immediate&&out.max_power==10);
 r.immediate=true;r.max_power=23;assert(!decode_receipt(encode_receipt(r),out));
 r.max_power=22;r.hardware_max=22;r.profile=2;r.airtime=true;r.lab_override_allowed=true;r.lab_override_active=true;r.airtime_used=37000;r.airtime_limit=3600000;r.airtime_wait=0;
 raw=encode_receipt(r);assert(raw.size()==46&&decode_receipt(raw,out)&&out.airtime&&out.lab_override_active&&out.airtime_used==37000&&out.airtime_limit==3600000);
 raw[33]=2;assert(!decode_receipt(raw,out));raw[33]=3;raw[32]=0;assert(!decode_receipt(raw,out));
 r.profile=2;r.airtime_wait=3605;assert(!decode_receipt(encode_receipt(r),out));
 assert(valid_operation(Operation::AirtimeOverride,0)&&valid_operation(Operation::AirtimeOverride,1)&&!valid_operation(Operation::AirtimeOverride,2));
 AirtimeBudget b;b.limit_ms=1000;unsigned n=0;while(b.reserve(100,194))++n;assert(n>0&&b.used<=1000);
 assert(b.reserve(3604100,194));b.limit_ms=3600000;for(int i=0;i<1000;++i)assert(b.reserve(3604100,194));
 p::Node virtual_node;p::init_controls(virtual_node);virtual_node.bidirectional=true;
 auto legacy=p::entities(virtual_node);virtual_node.immediate=true;virtual_node.max_power=22;
 auto modern=p::entities(virtual_node);assert(modern.size()==legacy.size()+2);
 assert(modern[0].data!=legacy[0].data); // upper bound changed in NumberInfo
 virtual_node.airtime=true;assert(p::entities(virtual_node).size()==modern.size()+4);
 virtual_node.lab_override_allowed=true;assert(p::entities(virtual_node).size()==modern.size()+6);
 assert(modern[3].type==61&&modern[3].data==p::ping_info().data);assert(modern[4].type==16);
 // The finite catalog covers each admissible channel/profile pair once.
 Phy q{};std::set<uint32_t> seen;
 do {assert(scan_phy_allowed(q,ALL_CHANNELS,ALL_SCAN_PRESETS));assert(seen.insert(phy_code(q)).second);q=next_scan_phy(q,ALL_CHANNELS,ALL_SCAN_PRESETS);}while(q!=Phy{});
 assert(seen.size()==37);
 assert(!scan_phy_allowed(Phy{868300,125,9,5,8},ALL_CHANNELS,1));
 assert(next_scan_phy(Phy{},BOOTSTRAP_ONLY,1)==Phy{});
 std::cout<<"PASS: immediate codec, session isolation, interleaved ACK/retry, capability bounds, ping, configurable airtime\n";
}
