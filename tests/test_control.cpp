#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Mac node{1,2,3,4,5,6},gw{7,8,9,10,11,12};
 Control c{node,5,9,Operation::Power,-3},d;
 auto b=encode_control(c);assert(decode_control(b,d)&&d.value==-3&&d.target==node);
 for(size_t i=0;i<b.size();++i)assert(!decode_control(Bytes(b.begin(),b.begin()+i),d));
 c.value=22;assert(decode_control(encode_control(c),d));c.value=23;assert(!decode_control(encode_control(c),d));c.value=-3;
 Receipt r{gw,3,4,0,-3,180,-90,11},rr;assert(decode_receipt(encode_receipt(r),rr)&&rr.power==-3&&rr.rssi==-90&&rr.interval==180);
 r.interval=0;assert(!decode_receipt(encode_receipt(r),rr));r.interval=600;assert(decode_receipt(encode_receipt(r),rr));
 Header h{gw,3,4,0,1,CONTROL_VERSION};auto hdr=header(h);hdr.resize(HEADER+TAG_SIZE+20);Header parsed;assert(parse_header(hdr,parsed)&&parsed.version==2);
 ResponseGuard guard;using D=ResponseGuard::Decision;assert(guard.check(h,c,node,5,8)==D::Reject);assert(guard.check(h,c,node,5,9)==D::New);assert(guard.check(h,c,node,5,9)==D::Duplicate);h.seq=3;assert(guard.check(h,c,node,5,9)==D::Reject);h.seq=5;assert(guard.check(h,c,node,6,9)==D::Reject);assert(guard.check(h,c,node,5,9)==D::New);
 Snapshot s{"tracker","Tracker",{{"lat","Latitude","deg","",6,41.9f},{"battery","Battery","V","voltage",2,NAN}}},out;bool modern=false;
 assert(encode(s,b)&&decode_snapshot(b,out,modern)&&!modern);assert(encode_modern(s,b)&&decode_snapshot(b,out,modern)&&modern);
 auto descriptor=s;s.fields[0].value=42;assert(encode_values(s,b)&&b.size()==15&&decode_values(b,descriptor,out)&&out.fields[0].value==42&&std::isnan(out.fields[1].value));
 auto changed=descriptor;changed.fields[0].name="Different";assert(!decode_values(b,changed,out));b.push_back(0);assert(!decode_values(b,descriptor,out));
 // A missing fragment is recovered by retransmitting the identical message; completed duplicates are not reapplied.
 Assembly a;Bytes joined,chunk(CHUNK,1),tail(5,2);Header f{node,5,10,1,2};assert(!a.accept(f,tail,1,joined));f.index=0;assert(a.accept(f,chunk,1000,joined));assert(!a.accept(f,chunk,2000,joined));
 Assembly expired;f.seq=11;f.index=1;assert(!expired.accept(f,tail,1,joined));f.index=0;assert(!expired.accept(f,chunk,31001,joined));f.index=1;assert(expired.accept(f,tail,31002,joined));
 Phy slow{868300,125,9,8,32},wide{868300,250,8,6,16},restored;
 assert(slow.valid()&&wide.valid()&&decode_phy(phy_code(slow),restored)&&restored==slow);
 assert(!decode_phy(0x7fff,restored)&&!decode_phy(0,restored));
 assert(operation_phy(Operation::ProfilePrepare,profile_token(42,wide))==wide);
 assert(!valid_operation(Operation::ProfilePrepare,0));
 assert(!Phy({869525,250,7,5,8}).valid());
 assert(phy_airtime_ms(194,slow)>airtime_ms(194)&&phy_airtime_ms(194,slow)<4000);
 for(auto f:OPERATING_CHANNELS)for(unsigned bw:{125u,250u})for(unsigned sf=7;sf<=9;++sf)for(unsigned cr=5;cr<=8;++cr)for(unsigned pre=8;pre<=32;++pre){
  Phy candidate{f,uint16_t(bw),uint8_t(sf),uint8_t(cr),uint8_t(pre)};
  if(candidate.valid()){assert(decode_phy(phy_code(candidate),restored)&&restored==candidate&&phy_airtime_ms(194,candidate)<4000);}
  else if(candidate.wire_valid())assert(decode_phy(phy_code(candidate),restored)&&restored==candidate&&(phy_code(candidate)&EXT_PHY));
  else assert(phy_code(candidate)==0);
 }
 AirtimeBudget slow_budget;slow_budget.phy=slow;assert(slow_budget.reserve(0,194)&&slow_budget.used==phy_airtime_ms(194,slow));
 AirtimeBudget budget;unsigned count=0;while(budget.reserve(100,194))++count;assert(count>0&&budget.used<=36000&&!budget.reserve(3599999,194));assert(budget.reserve(3604100,194));assert(airtime_ms(194)>300&&airtime_ms(194)<350);
 p::Node n;p::init_controls(n);n.bidirectional=true;assert(p::entities(n).size()==5&&p::states(n).size()==3);p::Bytes command;p::fixed_field(command,1,n.power.key);p::float_field(command,2,-3);uint32_t key;float v;assert(p::parse_command({51,command},key,v)&&key==n.power.key&&v==-3);command.clear();p::fixed_field(command,1,n.power.key);assert(p::parse_command({51,command},key,v)&&v==0);p::uint_field(command,3,1);assert(!p::parse_command({51,command},key,v));
 std::cout<<"PASS: control/receipt codec, bounds, duplicate/replay guard, descriptor recovery, compact states, airtime budget, native Number/Button/Text messages\n";
}
