#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_gateway_survey/site_survey.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 ChannelPlan lab(0);for(uint32_t f=863075;f<=869925;f+=25)lab.add_lab(f);
 std::set<uint32_t> codes;unsigned valid=0,extended=0;std::array<bool,10> supported_bw{};std::array<bool,7> supported_sf{};
 for(auto f:plan_channels(lab))for(float bw:LORA_BW_KHZ)for(uint8_t sf=6;sf<=12;++sf)for(uint8_t cr=5;cr<=8;++cr)for(uint8_t pre=8;pre<=32;++pre){
  Phy q{f,bw,sf,cr,pre},decoded;
  if(!q.valid(lab)){assert(!q.wire_valid()&&!phy_code(q));continue;}
  const auto code=phy_code(q);assert(code&&codes.insert(code).second&&decode_phy(code,decoded)&&decoded==q);
  assert(phy_airtime_ms(194,q)<=3500);++valid;supported_bw[bw_index(bw)]=true;supported_sf[sf-6]=true;
  uint32_t max_id=code&WIDE_PHY?1023:code&EXT_PHY?4095:32767;
  for(uint32_t id:{1u,max_id})assert(operation_phy(Operation::ProfilePrepare,profile_token(id,q))==q);
  assert(!profile_token(max_id+1,q));if(code&WIDE_PHY)++extended;
 }
 assert(std::all_of(supported_bw.begin(),supported_bw.end(),[](bool x){return x;}));assert(std::all_of(supported_sf.begin(),supported_sf.end(),[](bool x){return x;}));
 assert(!Phy({868300,125,12,8,32}).valid());assert(!Phy({868300,125,6,5,8}).valid());assert(Phy({868300,500,12,5,8}).valid());assert(Phy({868300,62.5f,9,5,8}).valid());
 assert(!Phy({869525,250,10,5,8}).valid());assert(Phy({869525,250,10,5,8}).valid(lab));
 assert(!Phy({868300,63,7,5,8}).valid());assert(!Phy({868300,NAN,7,5,8}).valid());
 for(auto bw:LORA_BW_KHZ){auto ps=esphome::lora_gateway_survey::site_survey::profiles(868300,bw,7,5,8,0x1424);assert(ps[0].bw_hz==uint32_t(std::lround(bw*1000.f)));}
 std::cout<<"PASS: expanded PHY exhaustive round trips; "<<valid<<" admitted, "<<extended<<" new codes; all ten BWs and SF6-12 represented, 3.5s bound, band limits and canonical signed transaction IDs\n";
 Snapshot s{"node","Node",{{"relay","Relay","","",0,1},{"setpoint","Setpoint","C","temperature",0,22.5f},{"press","Press","","",0,NAN}}};s.fields[0].kind=EntityKind::Switch;s.fields[1].kind=EntityKind::Number;s.fields[1].minimum=10;s.fields[1].maximum=30;s.fields[1].step=.5f;s.fields[2].kind=EntityKind::Button;
 Bytes raw;Snapshot d;bool modern=false;assert(encode_modern(s,raw)&&decode_snapshot(raw,d,modern)&&modern&&d.fields[1].step==.5f&&d.fields[2].kind==EntityKind::Button);
 for(size_t i=0;i<raw.size();++i)assert(!decode_snapshot(Bytes(raw.begin(),raw.begin()+i),d,modern));
 auto hash=schema_fingerprint(s);auto prior=s;s.fields[1].value=24.5f;s.fields[0].value=NAN;assert(schema_fingerprint(s)==hash&&encode_values(s,raw)&&decode_values(raw,prior,d)&&d.fields[1].value==24.5f&&std::isnan(d.fields[0].value));s.fields[1].step=1;assert(schema_fingerprint(s)!=hash);s.fields[1].step=0;assert(!encode_modern(s,raw));
 assert(number_allowed(22.5,10,30,.5)&&!number_allowed(22.6,10,30,.5)&&!number_allowed(32,10,30,.5)&&!number_allowed(NAN,10,30,.5));
 Control c;c.epoch=1;c.op=Operation::SetNumber;c.value=1;c.schema=hash;c.argument=22.5;Control read;raw=encode_control(c);assert(raw.size()==28&&decode_control(raw,read)&&read.schema==hash&&read.argument==22.5f);for(size_t i=0;i<raw.size();++i)assert(!decode_control(Bytes(raw.begin(),raw.begin()+i),read));c.sequence=1;assert(!decode_control(encode_control(c),read));c.sequence=0;c.schema=0;assert(!decode_control(encode_control(c),read));
 p::Entity e;e.kind=EntityKind::Switch;e.key=17;assert(p::sensor_info(e).type==17&&p::sensor_state(e).type==26&&p::sensor_state(e).data.back()==1);e.kind=EntityKind::Button;assert(p::sensor_info(e).type==61);p::Node node;node.sensors.push_back(e);assert(p::states(node).empty());e.kind=EntityKind::Number;assert(p::sensor_info(e).type==49&&p::sensor_state(e).type==50);
 p::Bytes b;p::fixed_field(b,1,123);uint32_t key;float v;assert(p::parse_command({33,b},key,v)&&key==123&&v==0);p::uint_field(b,2,1);assert(p::parse_command({33,b},key,v)&&v==1);p::uint_field(b,2,1);assert(!p::parse_command({33,b},key,v));
 std::cout<<"PASS: typed switch/button/number descriptors, stateless button, number traits and compact states, authenticated command extension and strict native command parser\n";
}
