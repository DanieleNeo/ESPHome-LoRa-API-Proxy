#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace api=esphome::lora_api_gateway::protocol;
int main(){
 assert(schema_registry_valid());
 for(const auto &s:ENTITY_SCHEMAS){
  assert(entity_schema(s.kind)==&s);
  assert(has_entity_state(s.kind)==(s.kind!=EntityKind::Button));
  assert(esphome::lora_api_node::event_default(s.kind)==s.event_default);
  if(s.command!=Operation::None){assert(command_schema(s.command)==&s&&native_command_schema(s.command_message)==&s&&valid_operation(s.command,31)&&!valid_operation(s.command,32));}
  Field f;f.kind=s.kind;Bytes b;for(const auto &other:ENTITY_SCHEMAS)if(other.kind!=s.kind&&other.command!=Operation::None)assert(!entity_command_allowed(f,other.command,0,{},{}));
  if(s.extended_only){size_t pos=0;assert(!put_entity_traits(b,f,false)&&!get_entity_traits(b,pos,f,false));}
 }
 assert(!entity_schema(EntityKind(255))&&!command_schema(Operation::None)&&!command_schema(Operation(255))&&!native_command_schema(0)&&!native_command_schema(65535));
 Field f;f.kind=EntityKind(255);Bytes b;size_t pos=0;assert(!put_typed_value(b,f)&&!get_typed_value(b,pos,f));
 f.kind=EntityKind::Numeric;f.decimals=1;f.value=3.21f;Field g=f;g.value=3.22f;assert(!state_equal(f,g)&&entity_state_equal(f,g,true));g.value=3.4f;assert(!entity_state_equal(f,g,true));g.value=NAN;assert(!entity_state_equal(f,g));f.value=NAN;assert(entity_state_equal(f,g));
 f.kind=g.kind=EntityKind::Number;f.value=3.21f;g.value=3.22f;assert(!entity_state_equal(f,g,true));
 f.kind=g.kind=EntityKind::Light;f.light_state={35,1,1};g.light_state=f.light_state;g.light_state[2]=2;assert(!entity_state_equal(f,g));
 f.kind=g.kind=EntityKind::Climate;climate_set_state(f,3,4,20,22,NAN);climate_set_state(g,3,4,20,23,NAN);assert(!entity_state_equal(f,g));
 f.kind=g.kind=EntityKind::Text;f.text_valid=g.text_valid=false;f.text="a";g.text="b";assert(entity_state_equal(f,g));g.text_valid=true;assert(!entity_state_equal(f,g));
 f.kind=g.kind=EntityKind::Button;assert(entity_state_equal(f,g));
 api::Bytes data;api::fixed_field(data,1,123);api::uint_field(data,2,1);api::EntityRequest request;assert(api::parse_entity_request({33,data},request)&&request.key==123&&request.value==1);
 f.kind=EntityKind::Switch;assert(entity_command_allowed(f,Operation::SetSwitch,request.value,request.light,request.climate));assert(!entity_command_allowed(f,Operation::SetSwitch,2,{},{}));
 assert(!api::parse_entity_request({255,data},request));assert(request.key==123); // rejection does not replace valid request
 std::cout<<"PASS: schema registry, native command mapping, cross-kind rejection, legacy limits and shared state comparison\n";
}
