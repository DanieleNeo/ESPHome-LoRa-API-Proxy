#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
using namespace esphome::lora_api_node;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot s{"node","Node",{{"mode","Mode","","",0,0}}};s.extended=true;auto &f=s.fields[0];f.kind=EntityKind::Select;f.options={"Off","Eco","Boost"};f.state_class=0;
 Bytes b;assert(encode_modern(s,b));Snapshot decoded;bool modern=false;assert(decode_snapshot(b,decoded,modern)&&modern&&decoded.fields[0].options==f.options&&decoded.fields[0].value==0);
 for(size_t i=0;i<b.size();++i)assert(!decode_snapshot(Bytes(b.begin(),b.begin()+i),decoded,modern));
 auto changed=s;changed.fields[0].value=2;uint32_t mask;assert(encode_delta(s,changed,3,b,mask)&&mask==1&&decode_delta(b,s,3,decoded,mask)&&decoded.fields[0].value==2);b.back()=3;assert(!decode_delta(b,s,3,decoded,mask));
 changed.fields[0].value=NAN;assert(encode_values(changed,b)&&decode_values(b,s,decoded)&&std::isnan(decoded.fields[0].value));
 changed=s;std::swap(changed.fields[0].options[0],changed.fields[0].options[1]);assert(schema_fingerprint(changed)!=schema_fingerprint(s));changed=s;changed.fields[0].options={"same","same"};assert(!encode_modern(changed,b));changed=s;changed.extended=false;assert(!encode_modern(changed,b));changed=s;changed.fields[0].value=1.5;assert(!encode_values(changed,b));
 Control c{{1,2,3,4,5,6},1,0,Operation::SetSelect,0,schema_fingerprint(s),2};Control d;assert(decode_control(encode_control(c),d)&&d.op==c.op&&d.argument==2);assert(!select_allowed(3,3)&&!select_allowed(1.5,3));
 p::Entity e;e.kind=EntityKind::Select;e.key=17;e.options=f.options;e.receive(2,1);assert(p::sensor_info(e).type==52&&p::sensor_state(e).type==53);p::Bytes expected;p::fixed_field(expected,1,17);p::str_field(expected,2,"Boost");assert(p::sensor_state(e).data==expected);uint32_t key;std::string option;assert(p::parse_select_command({54,expected},key,option)&&key==17&&option=="Boost");expected.push_back(18);assert(!p::parse_select_command({54,expected},key,option));
 Field a{"a","A","","",2,10},z=a;z.value=10.25;assert(!threshold_changed(a,z,.5));z.value=10.5;assert(threshold_changed(a,z,.5));z.value=NAN;assert(threshold_changed(a,z,.5)&&!threshold_changed(z,z,.5));
 assert(!gps_changed(41,12,41.00001f,12,10));assert(gps_changed(41,12,41.0002f,12,10));assert(gps_changed(41,12,NAN,NAN,10));assert(!gps_changed(NAN,NAN,NAN,NAN,10));assert(gps_distance_m(0,179.99999f,0,-179.99999f)<5);assert(event_default(EntityKind::Select));
 std::cout<<"PASS: Select descriptor/options, compact/delta, invalid option, schema binding, native API encoding, numeric and GPS thresholds\n";
}
