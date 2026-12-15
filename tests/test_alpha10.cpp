#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot s{"node","Node",{{"thermostat","Thermostat","","",1,NAN}}};s.extended=true;auto &f=s.fields[0];f.kind=EntityKind::Climate;f.climate_modes=9;f.climate_flags=CL_CURRENT|CL_ACTION;f.minimum=10;f.maximum=30;f.step=.5f;f.state_class=0;
 climate_set_state(f,3,4,20.5,22,NAN);Bytes b;Snapshot out;bool modern=false;assert(encode_modern(s,b)&&decode_snapshot(b,out,modern)&&out.fields[0].climate_state==f.climate_state&&out.fields[0].climate_modes==9);for(size_t i=0;i<b.size();++i)assert(!decode_snapshot(Bytes(b.begin(),b.begin()+i),out,modern));
 auto changed=s;climate_set_state(changed.fields[0],3,3,20,23,NAN);uint32_t mask;assert(schema_fingerprint(s)==schema_fingerprint(changed));assert(encode_delta(s,changed,1,b,mask)&&decode_delta(b,s,1,out,mask)&&out.fields[0].climate_state==changed.fields[0].climate_state);assert(esphome::lora_api_node::event_default(f.kind)&&esphome::lora_api_node::event_state_changed(f,changed.fields[0]));
 changed.fields[0].climate_state={255};assert(encode_delta(s,changed,1,b,mask)&&decode_delta(b,s,1,out,mask)&&std::isnan(out.fields[0].value));changed.fields[0].climate_state[1]=1;assert(!encode_values(changed,b));
 p::Bytes data;p::fixed_field(data,1,123);p::uint_field(data,2,1);p::uint_field(data,3,3);p::uint_field(data,4,1);p::float_field(data,5,23.5);ClimateCommand cmd;uint32_t key;assert(p::parse_climate_command({48,data},key,cmd)&&key==123&&climate_allowed(f,cmd));
 Control c;c.target={1,2,3,4,5,6};c.epoch=1;c.op=Operation::SetClimate;c.schema=schema_fingerprint(s);c.climate=cmd;Control z;auto wire=encode_control(c);assert(wire.size()==34&&decode_control(wire,z)&&z.climate.temps[0]==23.5);for(size_t i=0;i<wire.size();++i)assert(!decode_control(Bytes(wire.begin(),wire.begin()+i),z));
 cmd.temps[0]=31;assert(!climate_allowed(f,cmd));cmd.temps[0]=22;cmd.mode=2;assert(!climate_allowed(f,cmd));cmd.mode=0;cmd.flags=CL_LOW|CL_HIGH;cmd.temps={0,24,20};assert(!basic_climate_command(cmd));cmd.temps={0,20,24};assert(!climate_allowed(f,cmd));f.climate_flags|=CL_DUAL;assert(climate_allowed(f,cmd));f.climate_flags=(f.climate_flags&~CL_DUAL)|CL_DUAL_REQUIRED;assert(climate_allowed(f,cmd));cmd.flags=CL_TARGET;cmd.temps={22,0,0};assert(!climate_allowed(f,cmd));
 p::uint_field(data,12,1);assert(!p::parse_climate_command({48,data},key,cmd));p::Entity e;e.kind=EntityKind::Climate;e.climate_modes=f.climate_modes;e.climate_flags=f.climate_flags;e.climate_state=f.climate_state;e.receive(3,1);assert(p::sensor_info(e).type==46&&p::sensor_state(e).type==47);e.received=false;auto m=p::sensor_state(e);assert(m.type==47&&m.data.size()==8); // key + missing_state
 std::cout<<"PASS: Climate catalog, typed state, delta, missing state, atomic commands, ranges, modes, dual target and malformed frames\n";
}
