#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot s{"node","Node",{{"cover","Cover","","blind",0,pack24(20,70,1)}}};s.extended=true;auto &f=s.fields[0];f.kind=EntityKind::Cover;f.cover_traits=63;f.state_class=0;
 Bytes b;assert(encode_modern(s,b));Snapshot out;bool modern=false;assert(decode_snapshot(b,out,modern)&&out.fields[0].value==f.value&&out.fields[0].cover_traits==63);for(size_t i=0;i<b.size();++i)assert(!decode_snapshot(Bytes(b.begin(),b.begin()+i),out,modern));
 auto changed=s;changed.fields[0].value=pack24(20,70,0);uint32_t mask;assert(schema_fingerprint(s)==schema_fingerprint(changed));assert(encode_delta(s,changed,1,b,mask)&&decode_delta(b,s,1,out,mask)&&out.fields[0].value==changed.fields[0].value);assert(esphome::lora_api_node::event_default(f.kind)&&esphome::lora_api_node::event_state_changed(f,changed.fields[0]));
 changed.fields[0].cover_traits=64;assert(!encode_modern(changed,b));changed=s;changed.fields[0].value=pack24(101,0,0);assert(!encode_values(changed,b));
 b.clear();p::fixed_field(b,1,123);p::uint_field(b,4,1);p::float_field(b,5,.25);p::uint_field(b,6,1);p::float_field(b,7,.75);float arg;uint32_t key;assert(p::parse_cover_command({30,b},key,arg)&&key==123&&arg==pack24(3,25,75)&&cover_allowed(63,arg));assert(!cover_allowed(COVER_POSITION,arg));
 Control c;c.target={1,2,3,4,5,6};c.epoch=1;c.op=Operation::SetCover;c.schema=schema_fingerprint(s);c.argument=arg;Control z;auto wire=encode_control(c);assert(wire.size()==28&&decode_control(wire,z)&&z.argument==arg);for(size_t i=0;i<wire.size();++i)assert(!decode_control(Bytes(wire.begin(),wire.begin()+i),z));
 b.clear();p::fixed_field(b,1,123);p::uint_field(b,8,1);assert(p::parse_cover_command({30,b},key,arg)&&cover_stop(arg)&&!cover_allowed(0,arg));p::uint_field(b,4,1);assert(!p::parse_cover_command({30,b},key,arg));
 assert(cover_allowed(0,pack24(CV_POSITION,100,0)));assert(!cover_allowed(0,pack24(CV_POSITION,50,0)));assert(!valid_cover_command(pack24(CV_STOP,1,0)));assert(!valid_cover_command(NAN));
 p::Entity e;e.kind=EntityKind::Cover;e.cover_traits=63;e.receive(f.value,1);assert(p::sensor_info(e).type==13&&p::sensor_state(e).type==22);
 p::Node n;n.sensors.push_back(e);assert(p::states(n).size()==1);n.sensors[0].receive(pack24(255,255,0),2);assert(p::states(n).empty());n.sensors[0].receive(pack24(20,255,0),3);assert(p::states(n).empty());n.sensors[0].cover_traits=0;assert(p::states(n).size()==1);
 std::cout<<"PASS: Cover descriptor, state, delta, schema, native API commands, capability/range checks, malformed data\n";
}
