#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 ChannelPlan lab(0);for(uint32_t f=863075;f<=869925;f+=25)lab.add_lab(f);
 assert(plan_channels(lab).size()==275&&next_scan_channel(869925,lab)==863075);
 std::set<uint32_t> codes;unsigned checked=0;
 for(auto f:plan_channels(lab))for(uint16_t bw:{125,250})for(uint8_t sf=7;sf<=9;++sf)for(uint8_t cr=5;cr<=8;++cr)for(uint8_t pre=8;pre<=32;++pre){
  Phy q{f,bw,sf,cr,pre},decoded;
  if(!q.valid(lab)){assert(!q.wire_valid()&&!phy_code(q));continue;}
  auto code=phy_code(q);assert(code&&codes.insert(code).second&&decode_phy(code,decoded)&&decoded==q);
  for(uint32_t id:{1u,4095u}){auto token=profile_token(id,q);assert(token>0&&operation_phy(Operation::ProfilePrepare,token)==q);}
  assert(phy_airtime_ms(194,q)<4000);++checked;
 }
 assert(checked==163200); // 275*300 + 269*300 (strict nominal edges)
 Phy q{865000,250,8,7,16};assert(q.valid(lab)&&!q.valid()&&!q.valid(BOOTSTRAP_ONLY));assert(profile_token(4096,q)==0);
 Phy low{863075,250,7,5,8},high{869925,250,7,5,8};assert(!low.valid(lab)&&!high.valid(lab));
 assert(!Phy({863000,125,7,5,8}).valid(lab));assert(!Phy({870000,125,7,5,8}).valid(lab));
 ChannelPlan subset(0);subset.add_lab(868300);subset.add_lab(865000);assert(q.valid(subset)&&!Phy({865025,125,7,5,8}).valid(subset));
 assert(!decode_phy(EXT_PHY|262143,q));
 std::cout<<"PASS: exhaustive laboratory PHY/token round trips, local allowlist, legacy code compatibility, nominal bandwidth edges ("<<checked<<" profiles)\n";
 Snapshot s{"test-node","Test node",{{"temp","Temp","C","temperature",1,20.5f},{"door","Door","","door",0,0},{"message","Message","","",0,NAN}}};
 s.fields[1].kind=EntityKind::Binary;s.fields[2].kind=EntityKind::Text;s.fields[2].text_valid=true;s.fields[2].text="Caff\xc3\xa8";
 Snapshot decoded;Bytes b;bool modern=false;assert(!encode(s,b));assert(encode_modern(s,b)&&b[0]==0&&b[1]==255&&decode_snapshot(b,decoded,modern)&&modern);
 assert(decoded.fields[1].kind==EntityKind::Binary&&decoded.fields[1].value==0&&decoded.fields[2].text==s.fields[2].text&&decoded.fields[2].text_valid);
 for(size_t n=0;n<b.size();++n)assert(!decode_snapshot(Bytes(b.begin(),b.begin()+n),decoded,modern));
 auto desc=s;auto hash=schema_fingerprint(s);s.fields[1].value=1;s.fields[2].text="";assert(schema_fingerprint(s)==hash&&encode_values(s,b)&&decode_values(b,desc,decoded)&&decoded.fields[2].text_valid&&decoded.fields[2].text.empty());
 s.fields[1].value=NAN;s.fields[2].text_valid=false;assert(encode_values(s,b)&&decode_values(b,desc,decoded)&&std::isnan(decoded.fields[1].value)&&!decoded.fields[2].text_valid);
 auto bad=b;bad[11]=3;assert(!decode_values(bad,desc,decoded));bad=b;bad.push_back(1);assert(!decode_values(bad,desc,decoded));
 s.fields[2].text_valid=true;s.fields[2].text=std::string(65,'a');assert(!encode_modern(s,b)&&!encode_values(s,b));assert(!valid_text("\xc0\xaf")&&!valid_text("\xed\xa0\x80")&&!valid_text("\xf4\x90\x80\x80")&&!valid_text("\xc3"));
 p::Entity e;e.kind=EntityKind::Text;e.key=123;e.id="message";e.receive_text("",true,1);assert(e.valid()&&e.dirty&&p::sensor_info(e).type==18&&p::sensor_state(e).type==27);e.dirty=false;e.receive_text("",true,2);assert(!e.dirty);e.receive_text("value",true,3);assert(e.dirty);e.expire(900003);assert(!e.valid()&&p::sensor_state(e).data.back()==1);
 p::Entity binary;binary.kind=EntityKind::Binary;binary.key=124;binary.receive(0,1);assert(binary.valid()&&p::sensor_info(binary).type==12&&p::sensor_state(binary).type==21);binary.receive(NAN,2);assert(!binary.valid());
 std::cout<<"PASS: typed descriptors/compact frames, UTF-8/length bounds, malformed packets, missing versus empty text, native binary/text API messages and expiration\n";
}
