// Build this same fixture against alpha10 and later headers to compare wire bytes.
#include "components/lora_api_wire/delta.h"
#include "components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
#include <iomanip>
using namespace esphome::lora_api_wire;
namespace api=esphome::lora_api_gateway::protocol;
void emit(const std::string &name,const Bytes &b){std::cout<<name<<' ';for(auto v:b)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);std::cout<<std::dec<<'\n';}
void emit_message(const std::string &name,const api::Message &m){emit(name,api::inner(m));}
Snapshot fixture(){
 Snapshot s{"node","Native entities",{}};s.extended=true;
 for(unsigned i=0;i<10;++i){Field f{"entity_"+std::to_string(i),"Entity "+std::to_string(i),"","",2,0};f.kind=EntityKind(i);f.icon="mdi:test";f.category=2;
  if(i==0){f.value=3.25f;f.unit="V";f.cls="voltage";f.state_class=1;}
  if(i==1||i==3)f.value=1;
  if(i==2){f.text_valid=true;f.text="test UTF-8 \xc3\xa8";}
  if(i==5){f.minimum=0;f.maximum=100;f.step=.5f;f.value=12.5f;}
  if(i==6){f.options={"Eco","Normal","Boost"};f.value=1;}
  if(i==7){f.light_modes={35,47};f.minimum=153;f.maximum=500;f.light_state={35,1,128,255,255,20,30,0,0,0,0,0};f.value=1;}
  if(i==8){f.cover_traits=63;f.value=pack24(65,40,1);}
  if(i==9){f.climate_modes=9;f.climate_flags=CL_CURRENT|CL_ACTION;f.minimum=10;f.maximum=30;f.step=.5f;climate_set_state(f,3,4,20.5,22,NAN);}
  s.fields.push_back(f);
 }
 return s;
}
void snap(const std::string &label,const Snapshot &s){
 Bytes b;Snapshot out;bool modern=false;assert(encode_modern(s,b));emit(label+"_descriptor",b);assert(decode_snapshot(b,out,modern));assert(encode_modern(out,b));emit(label+"_roundtrip",b);Bytes hash;put32(hash,schema_fingerprint(s));emit(label+"_fingerprint",hash);assert(encode_values(s,b));emit(label+"_full",b);assert(decode_values(b,out,out));
}
int main(){
 auto s=fixture();snap("extended",s);auto missing=s;for(auto &f:missing.fields){f.value=NAN;f.text_valid=false;f.light_state={};f.climate_state={255};}snap("missing",missing);
 auto changed=s;changed.fields[0].value=4.5;changed.fields[1].value=0;changed.fields[2].text="changed";changed.fields[3].value=0;changed.fields[5].value=45;changed.fields[6].value=2;changed.fields[7].light_state[2]=222;changed.fields[8].value=pack24(12,65,2);climate_set_state(changed.fields[9],3,3,21,23,NAN);
 Bytes b;uint32_t mask;Snapshot out;assert(encode_delta(s,changed,42,b,mask));emit("delta",b);assert(decode_delta(b,s,42,out,mask));assert(encode_values(out,b));emit("delta_reconstructed",b);
 auto old=s;old.extended=false;old.fields.resize(6);snap("legacy_typed",old);old.fields.resize(1);snap("legacy_numeric",old);assert(encode(old,b));emit("legacy_raw",b);
 for(unsigned i=0;i<s.fields.size();++i){auto &f=s.fields[i];api::Entity e;e.id=f.id;e.name=f.name;e.key=api::entity_key(e.id);e.kind=f.kind;e.unit=f.unit;e.device_class=f.cls;e.icon=f.icon;e.category=f.category;e.state_class=f.state_class;e.decimals=f.decimals;e.minimum=f.minimum;e.maximum=f.maximum;e.step=f.step;e.options=f.options;e.cover_traits=f.cover_traits;e.light_modes=f.light_modes;e.light_state=f.light_state;e.climate_modes=f.climate_modes;e.climate_flags=f.climate_flags;e.climate_unit=f.climate_unit;e.climate_current_step=f.climate_current_step;e.climate_state=f.climate_state;e.value=f.value;e.text=f.text;e.text_valid=f.text_valid;e.received=true;
  emit_message("api_info_"+std::to_string(i),api::sensor_info(e));if(i!=4){emit_message("api_state_"+std::to_string(i),api::sensor_state(e));e.received=false;emit_message("api_missing_"+std::to_string(i),api::sensor_state(e));}
 }
 for(unsigned i=15;i<=21;++i){Control c;c.target={1,2,3,4,5,6};c.epoch=42;c.op=Operation(i);c.value=i-15;c.schema=schema_fingerprint(s);c.argument=i==15?1:i==17?23.5f:i==18?2:i==20?pack24(CV_POSITION,65,0):0;if(i==19){c.light.flags=3;c.light.on=1;c.light.v[0]=.5f;}if(i==21){c.climate.flags=CL_MODE|CL_TARGET;c.climate.mode=3;c.climate.temps[0]=22;}b=encode_control(c);Control d;assert(decode_control(b,d));emit("command_"+std::to_string(i),b);}
}
