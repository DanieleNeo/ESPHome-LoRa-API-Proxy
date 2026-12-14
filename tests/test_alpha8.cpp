#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot s{"node","Node",{{"lamp","Lamp","","",0,0}}};s.extended=true;auto &f=s.fields[0];f.kind=EntityKind::Light;f.light_modes={35,11};f.minimum=153;f.maximum=500;f.state_class=0;f.light_state={35,1,128,255,255,0,0,0,0,0,250,0};
 Bytes b;assert(encode_modern(s,b));Snapshot out;bool modern=false;assert(decode_snapshot(b,out,modern)&&out.fields[0].light_state==f.light_state&&out.fields[0].light_modes==f.light_modes);for(size_t i=0;i<b.size();++i)assert(!decode_snapshot(Bytes(b.begin(),b.begin()+i),out,modern));
 auto changed=s;changed.fields[0].light_state[5]=77;uint32_t mask;assert(schema_fingerprint(s)==schema_fingerprint(changed));assert(encode_delta(s,changed,1,b,mask)&&decode_delta(b,s,1,out,mask)&&out.fields[0].light_state[5]==77);assert(esphome::lora_api_node::event_state_changed(f,changed.fields[0]));
 b.clear();p::fixed_field(b,1,123);p::uint_field(b,2,1);p::uint_field(b,3,1);p::uint_field(b,4,1);p::float_field(b,5,.25);p::uint_field(b,6,1);p::float_field(b,7,1);p::uint_field(b,14,1);p::uint_field(b,15,1500);p::uint_field(b,22,1);p::uint_field(b,23,35);LightCommand l;uint32_t key;assert(p::parse_light_command({32,b},key,l)&&key==123&&light_allowed(f,l));
 Control c;c.target={1,2,3,4,5,6};c.epoch=1;c.op=Operation::SetLight;c.schema=schema_fingerprint(s);c.light=l;Control z;auto wire=encode_control(c);assert(wire.size()==74&&decode_control(wire,z)&&z.light.v==l.v&&z.light.flags==l.flags);for(size_t i=0;i<wire.size();++i)assert(!decode_control(Bytes(wire.begin(),wire.begin()+i),z));
 l.mode=11;assert(!light_allowed(f,l));l.mode=35;l.v[0]=NAN;assert(!light_allowed(f,l));b.push_back(13);assert(!p::parse_light_command({32,b},key,l));
 p::Entity e;e.kind=EntityKind::Light;e.light_modes=f.light_modes;e.light_state=f.light_state;e.receive(1,1);assert(p::sensor_info(e).type==15&&p::sensor_state(e).type==24);
 std::cout<<"PASS: Light descriptor, state, delta, schema, native API partial fields, atomic control, malformed data and capability validation\n";
}
