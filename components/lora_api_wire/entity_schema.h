#pragma once
#include "wire.h"
namespace esphome::lora_api_wire {
enum class Operation:uint8_t { None=0, Power=1, Interval=2, Snapshot=3, Ping=4, Frequency=5, ChannelPrepare=6, ChannelCommit=7, ChannelVerify=8, ChannelFinalize=9, ProfilePrepare=10, ProfileCommit=11, ProfileVerify=12, ProfileFinalize=13, AirtimeOverride=14, SetSwitch=15, PressButton=16, SetNumber=17, SetSelect=18, SetLight=19, SetCover=20, SetClimate=21, SetFan=22, SetLock=23, SetValve=24, PassiveSurvey=25, PowerTrial=26 };
// Stable wire kind and operation IDs, state representation, descriptor traits,
// default event policy, and ESPHome native API message IDs in one registry.
enum class StateEncoding:uint8_t { Float, Boolean, Text, None, Option, Light, Cover, Climate, Fan, Lock, Valve };
enum class TraitEncoding:uint8_t { None, Number, Select, Light, Cover, Climate, Fan, Lock, Valve };
struct EntitySchema {
 EntityKind kind;
 StateEncoding state;
 TraitEncoding traits;
 Operation command;
 bool extended_only, event_default;
 uint8_t info_message, state_message, command_message;
};
inline constexpr std::array<EntitySchema,13> ENTITY_SCHEMAS{{
 {EntityKind::Numeric,StateEncoding::Float,TraitEncoding::None,Operation::None,false,false,16,25,0},
 {EntityKind::Binary,StateEncoding::Boolean,TraitEncoding::None,Operation::None,false,true,12,21,0},
 {EntityKind::Text,StateEncoding::Text,TraitEncoding::None,Operation::None,false,false,18,27,0},
 {EntityKind::Switch,StateEncoding::Boolean,TraitEncoding::None,Operation::SetSwitch,false,true,17,26,33},
 {EntityKind::Button,StateEncoding::None,TraitEncoding::None,Operation::PressButton,false,false,61,0,62},
 {EntityKind::Number,StateEncoding::Float,TraitEncoding::Number,Operation::SetNumber,false,true,49,50,51},
 {EntityKind::Select,StateEncoding::Option,TraitEncoding::Select,Operation::SetSelect,true,true,52,53,54},
 {EntityKind::Light,StateEncoding::Light,TraitEncoding::Light,Operation::SetLight,true,true,15,24,32},
 {EntityKind::Cover,StateEncoding::Cover,TraitEncoding::Cover,Operation::SetCover,true,true,13,22,30},
 {EntityKind::Climate,StateEncoding::Climate,TraitEncoding::Climate,Operation::SetClimate,true,true,46,47,48},
 {EntityKind::Fan,StateEncoding::Fan,TraitEncoding::Fan,Operation::SetFan,true,true,14,23,31},
 {EntityKind::Lock,StateEncoding::Lock,TraitEncoding::Lock,Operation::SetLock,true,true,58,59,60},
 {EntityKind::Valve,StateEncoding::Valve,TraitEncoding::Valve,Operation::SetValve,true,true,109,110,111},
}};
inline constexpr const EntitySchema *entity_schema(EntityKind kind) {
 for(const auto &s:ENTITY_SCHEMAS)if(s.kind==kind)return &s;
 return nullptr;
}
inline constexpr const EntitySchema *command_schema(Operation op) {
 if(op!=Operation::None)for(const auto &s:ENTITY_SCHEMAS)if(s.command==op)return &s;
 return nullptr;
}
inline constexpr const EntitySchema *native_command_schema(uint16_t message) {
 if(message)for(const auto &s:ENTITY_SCHEMAS)if(s.command_message==message)return &s;
 return nullptr;
}
inline constexpr bool schema_registry_valid(){
 for(size_t i=0;i<ENTITY_SCHEMAS.size();++i){const auto &a=ENTITY_SCHEMAS[i];
  if(!a.info_message||(a.state==StateEncoding::None)!=(a.state_message==0)||(a.command==Operation::None)!=(a.command_message==0))return false;
  for(size_t j=0;j<i;++j){const auto &b=ENTITY_SCHEMAS[j];if(a.kind==b.kind||a.info_message==b.info_message||(a.state_message&&a.state_message==b.state_message)||(a.command_message&&a.command_message==b.command_message)||(a.command!=Operation::None&&a.command==b.command))return false;}
 }return true;
}
static_assert(schema_registry_valid(),"Duplicate or inconsistent entity schema");
inline constexpr bool has_entity_state(EntityKind kind){auto s=entity_schema(kind);return s&&s->state!=StateEncoding::None;}
// Raw equality is used for delta transport; event equality rounds only ordinary numeric sensors.
inline bool entity_state_equal(const Field &a,const Field &b,bool event=false){
 if(a.kind!=b.kind)return false;
 const auto *schema=entity_schema(a.kind);if(!schema)return false;
 switch(schema->state){
 case StateEncoding::None:return true;
 case StateEncoding::Climate:return a.climate_state==b.climate_state;
 case StateEncoding::Light:return a.light_state==b.light_state;
 case StateEncoding::Text:return a.text_valid==b.text_valid&&(!a.text_valid||a.text==b.text);
 default:break;
 }
 bool av=std::isfinite(a.value),bv=std::isfinite(b.value);
 if(av!=bv)return false;
 if(!av)return true;
 if(event&&a.kind==EntityKind::Numeric){const double scale=std::pow(10.0,a.decimals);return std::round(double(a.value)*scale)==std::round(double(b.value)*scale);}
 return a.value==b.value;
}
}
