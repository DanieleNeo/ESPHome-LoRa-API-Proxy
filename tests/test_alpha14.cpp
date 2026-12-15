#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot base{"node","Node",{{"fan","Fan","","",0,pack24(1,100,0)},{"lock","Lock","","",0,1},{"valve","Valve","","water",0,pack24(50,1,0)}}};base.extended=true;
 auto &fan=base.fields[0];fan.kind=EntityKind::Fan;fan.actuator_traits=7;fan.fan_speed_count=65535;fan.state_class=0;
 auto &lock=base.fields[1];lock.kind=EntityKind::Lock;lock.actuator_traits=LOCK_OPEN;lock.state_class=0;
 auto &valve=base.fields[2];valve.kind=EntityKind::Valve;valve.actuator_traits=VALVE_POSITION|VALVE_STOP;valve.state_class=0;
 Bytes data;Snapshot out;bool modern=false;assert(encode_modern(base,data)&&decode_snapshot(data,out,modern)&&modern&&schema_fingerprint(base)==schema_fingerprint(out));
 assert(out.fields[0].fan_speed_count==65535&&out.fields[1].actuator_traits==LOCK_OPEN&&out.fields[2].actuator_traits==6);
 for(size_t i=0;i<3;i++)assert(state_equal(base.fields[i],out.fields[i]));
 for(size_t n=0;n<data.size();++n)assert(!decode_snapshot(Bytes(data.begin(),data.begin()+n),out,modern));
 auto next=base;next.fields[0].value=pack24(1,255,255);next.fields[1].value=2;next.fields[2].value=pack24(50,0,0);
 uint32_t mask=0;assert(encode_delta(base,next,8,data,mask)&&mask==7&&data.size()==17);assert(decode_delta(data,base,8,out,mask));for(size_t i=0;i<3;i++)assert(state_equal(next.fields[i],out.fields[i]));
 for(size_t n=0;n<data.size();++n)assert(!decode_delta(Bytes(data.begin(),data.begin()+n),base,8,out,mask));
 next=base;for(auto &f:next.fields)f.value=NAN;assert(encode_delta(base,next,8,data,mask)&&decode_delta(data,base,8,out,mask));for(auto &f:out.fields)assert(std::isnan(f.value));assert(encode_delta(out,base,9,data,mask)&&decode_delta(data,out,9,next,mask));
 for(unsigned m=1;m<=15;++m)for(unsigned f=0;f<=7;++f){if(f&~m)continue;for(uint16_t s:{uint16_t(1),uint16_t(100),uint16_t(65535)}){auto v=fan_pack_command(m,f,m&FN_SPEED?s:0);assert(fan_allowed(fan,v));Control c;c.epoch=1;c.schema=1;c.op=Operation::SetFan;c.argument=v;Control decoded;assert(decode_control(encode_control(c),decoded)&&decoded.argument==v);}}
 assert(!fan_allowed(fan,fan_pack_command(FN_SPEED,0,0)));auto limited=fan;limited.actuator_traits=0;limited.fan_speed_count=0;assert(!fan_allowed(limited,fan_pack_command(FN_SPEED,0,1))&&!fan_allowed(limited,fan_pack_command(FN_OSC,FN_OSC,0)));
 assert(lock_allowed(LOCK_OPEN,2)&&!lock_allowed(0,2)&&!lock_allowed(3,3));assert(valve_allowed(0,pack24(CV_POSITION,100,0))&&!valve_allowed(0,pack24(CV_POSITION,50,0))&&!valve_allowed(0,pack24(CV_STOP,0,0))&&!valve_allowed(7,pack24(CV_TILT,0,50)));
 p::EntityRequest req;p::Bytes msg;p::fixed_field(msg,1,42);p::uint_field(msg,2,1);p::uint_field(msg,3,1);p::uint_field(msg,6,1);p::uint_field(msg,7,1);p::uint_field(msg,8,1);p::uint_field(msg,9,1);p::uint_field(msg,10,1);p::uint_field(msg,11,65535);assert(p::parse_entity_request({31,msg},req)&&req.key==42&&req.value==fan_pack_command(15,7,65535));auto invalid=msg;p::uint_field(invalid,11,1);assert(!p::parse_entity_request({31,invalid},req));invalid=msg;p::uint_field(invalid,12,1);assert(!p::parse_entity_request({31,invalid},req));
 msg.clear();p::fixed_field(msg,1,42);assert(p::parse_entity_request({60,msg},req)&&req.value==0);p::uint_field(msg,3,1);assert(!p::parse_entity_request({60,msg},req));msg.clear();p::fixed_field(msg,1,42);p::str_field(msg,4,"1234");assert(!p::parse_entity_request({60,msg},req));
 msg.clear();p::fixed_field(msg,1,42);p::uint_field(msg,2,1);p::float_field(msg,3,.75);assert(p::parse_entity_request({111,msg},req)&&req.value==pack24(CV_POSITION,75,0));p::uint_field(msg,4,1);assert(!p::parse_entity_request({111,msg},req));
 p::Entity e;e.kind=EntityKind::Fan;e.key=42;e.actuator_traits=7;e.fan_speed_count=65535;e.receive(pack24(7,255,255),1);assert(p::sensor_info(e).type==14&&p::sensor_state(e).type==23);e.kind=EntityKind::Lock;e.receive(2,2);assert(p::sensor_info(e).type==58&&p::sensor_state(e).type==59);e.kind=EntityKind::Valve;e.receive(pack24(75,1,0),3);assert(p::sensor_info(e).type==109&&p::sensor_state(e).type==110);e.receive(NAN,4);assert(!p::native_state_available(e));e.kind=EntityKind::Fan;assert(!p::native_state_available(e));
 std::mt19937 rng(14);for(unsigned i=0;i<10000;++i){p::Message m{uint16_t(std::array<int,3>{31,60,111}[i%3]),{}};m.data.resize(rng()%40);for(auto &v:m.data)v=uint8_t(rng());p::parse_entity_request(m,req);}
 std::cout<<"PASS: Fan/Lock/Valve descriptor, compact state, property delta, missing/recovery, commands, capability guards, strict Native API parsing, 10000 malformed input trials\n";
}
