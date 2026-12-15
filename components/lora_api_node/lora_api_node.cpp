#include "esphome/components/lora_api_wire/delta.h"
#include "lora_api_node.h"
#include "esphome/components/lora_api_wire/traffic_schedule.h"
#include "esphome/components/lora_api_wire/compression.h"
#include "esphome/core/hal.h"
#include "esphome/core/application.h"
#include "entity_catalog.h"
#include "event_updates.h"
#include "passive_survey.h"
#include "esphome/core/log.h"
#include "esphome/components/lora_api_wire/epoch.h"
#include <esp_mac.h>
#include <nvs.h>
#ifdef USE_LAP_OTA_NODE
#include <esp_system.h>
static_assert(esphome::lora_api_wire::ota::esp32_boot_config_compatible(),
              "LoRa OTA requires application-controlled SDK rollback without eFuse anti-rollback");
#if defined(USE_SAFE_MODE) || defined(USE_OTA) || defined(USE_WEB_SERVER)
#error "LoRa OTA deployment requires exclusive boot confirmation and flash ownership"
#endif
#endif
#include "esphome/components/lora_api_wire/channel_radio.h"
namespace esphome::lora_api_node {
using namespace lora_api_wire;
static const char *const TAG="lora_api_node";
// Reserve an epoch before any encryption, then restore only settings allowed by local policy.
// Freeze the catalog before reserving an epoch or transmitting. No partial catalog is advertised.
bool LoraApiNode::prepare_catalog(){
 if(snapshot_.name.empty())snapshot_.name=App.get_name().c_str();
 if(snapshot_.friendly.empty()){
  const auto &friendly=App.get_friendly_name();
  if(!friendly.empty())snapshot_.friendly=friendly.c_str();
  if(snapshot_.friendly.empty())snapshot_.friendly=snapshot_.name;
 }
 if(auto_discovery_){
  adapters_.clear();snapshot_.fields.clear();
  std::vector<DiscoveredEntity> discovered;
  [[maybe_unused]] auto meta=[&](auto *entity,Field &f){
   if(!entity||entity->is_internal()||entity->is_disabled_by_default())return false;
#ifdef USE_DEVICES
   if(entity->get_device_id()!=0){ESP_LOGW(TAG,"Automatic discovery: sub-device entity omitted (not representable in current wire format)");return false;}
#endif
   std::array<char,OBJECT_ID_MAX_LEN> id{};std::array<char,ENTITY_NAME_BUF_SIZE> name{};std::array<char,MAX_DEVICE_CLASS_LENGTH> cls{};
   entity->write_object_id_to(id.data(),id.size());entity->write_name_to(name.data(),name.size());
   f.id=id.data();f.name=name.data();const char *device_class=entity->get_device_class_to(cls);f.cls=device_class?device_class:"";
   if(snapshot_.extended){std::array<char,MAX_ICON_LENGTH> icon{};const char *v=entity->get_icon_to(icon);f.icon=v?v:"";f.category=uint8_t(entity->get_entity_category());}
   return std::find(excluded_ids_.begin(),excluded_ids_.end(),f.id)==excluded_ids_.end();
  };
#ifdef USE_SENSOR
  for(auto *s:App.get_sensors()){
   if(std::find(excluded_.begin(),excluded_.end(),s)!=excluded_.end())continue;
   Field f;if(!meta(s,f))continue;const auto unit=s->get_unit_of_measurement_ref();f.unit=unit.empty()?"":unit.c_str();f.decimals=uint8_t(std::clamp<int>(s->get_accuracy_decimals(),0,7));if(snapshot_.extended)f.state_class=uint8_t(s->get_state_class());
   discovered.emplace_back(std::move(f),[s](Field &v){v.value=s->has_state()?s->state:NAN;});
  }
#endif
#ifdef USE_BINARY_SENSOR
  for(auto *s:App.get_binary_sensors()){
   Field f;if(!meta(s,f))continue;f.kind=EntityKind::Binary;
   discovered.emplace_back(std::move(f),[s](Field &v){v.value=s->has_state()?float(s->state):NAN;});
  }
#endif
#ifdef USE_TEXT_SENSOR
  for(auto *s:App.get_text_sensors()){
   Field f;if(!meta(s,f))continue;f.kind=EntityKind::Text;
   discovered.emplace_back(std::move(f),[s](Field &v){const auto &state=s->state;v.text_valid=s->has_state()&&valid_text(state);v.text=v.text_valid?state:std::string{};});
  }
#endif
  unsigned skipped=0;
  [[maybe_unused]] auto allowed=[&](const Field &f){
   if(std::find(actuator_ids_.begin(),actuator_ids_.end(),f.id)!=actuator_ids_.end())return true;
   ++skipped;ESP_LOGI(TAG,"ENTITY_SKIPPED id=%s reason=actuator_not_authorized",f.id.c_str());return false;
  };
#ifdef USE_SWITCH
  for(auto *s:App.get_switches()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Switch;
   EntityAdapter::Command apply=[s](const Control &command){const float v=command.argument;if(v!=0&&v!=1)return false;s->control(v!=0);return true;};
   discovered.emplace_back(std::move(f),[s](Field &v){v.value=s->has_state()?float(s->state):NAN;},std::move(apply));
  }
#endif
#ifdef USE_BUTTON
  for(auto *s:App.get_buttons()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Button;
   EntityAdapter::Command apply=[s](const Control &command){const float v=command.argument;if(v!=0)return false;s->press();return true;};
   discovered.emplace_back(std::move(f),[](Field &){},std::move(apply));
  }
#endif
#ifdef USE_NUMBER
  for(auto *s:App.get_numbers()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Number;
   const auto unit=s->get_unit_of_measurement_ref();f.unit=unit.empty()?"":unit.c_str();
   f.minimum=s->traits.get_min_value();f.maximum=s->traits.get_max_value();f.step=s->traits.get_step();
   EntityAdapter::Command apply=[s](const Control &command){const float v=command.argument;if(!number_allowed(v,s->traits.get_min_value(),s->traits.get_max_value(),s->traits.get_step()))return false;s->make_call().set_value(v).perform();return true;};
   discovered.emplace_back(std::move(f),[s](Field &v){v.value=s->has_state()?s->state:NAN;},std::move(apply));
  }
#endif
#ifdef USE_SELECT
  for(auto *s:App.get_selects()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Select;
   if(!snapshot_.extended){ESP_LOGE(TAG,"Select requires extended_catalog: %s",f.id.c_str());return false;}
   for(size_t i=0;i<s->size();++i)f.options.emplace_back(s->option_at(i));
   if(!valid_options(f.options)){ESP_LOGE(TAG,"Invalid Select options: %s",f.id.c_str());return false;}
   const auto options=f.options;
   EntityAdapter::Command apply=[s,options](const Control &command){const float v=command.argument;if(!select_allowed(v,options.size())||s->size()!=options.size())return false;for(size_t i=0;i<options.size();++i)if(options[i]!=s->option_at(i))return false;s->make_call().set_option(options[size_t(v)]).perform();return true;};
   discovered.emplace_back(std::move(f),[s](Field &v){v.value=NAN;if(s->size()!=v.options.size())return;for(size_t i=0;i<v.options.size();++i)if(v.options[i]!=s->option_at(i))return;auto index=s->active_index();if(index.has_value()&&*index<v.options.size())v.value=float(*index);},std::move(apply));
  }
#endif
#ifdef USE_LIGHT
  for(auto *s:App.get_lights()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Light;
   if(!snapshot_.extended){ESP_LOGE(TAG,"Light requires extended_catalog");return false;}
   auto traits=s->get_traits();for(uint8_t m:{1,3,7,11,19,35,39,47,51})if(traits.supports_color_mode(light::ColorMode(m)))f.light_modes.push_back(m);
   f.minimum=traits.get_min_mireds();f.maximum=traits.get_max_mireds();if(!valid_light_traits(f))return false;
   EntityAdapter::Command apply=[s,f](const Control &command){const auto &l=command.light;
    if(!light_allowed(f,l))return false;
    auto call=s->make_call();const auto &v=l.v;auto flags=l.flags;
    if(flags&128)call.set_color_mode(light::ColorMode(l.mode));
    if(flags&1)call.set_state(bool(l.on));
    if(flags&2)call.set_brightness(v[0]);
    if(flags&4){call.set_red(v[1]);call.set_green(v[2]);call.set_blue(v[3]);}
    if(flags&8)call.set_white(v[4]);
    if(flags&16)call.set_color_temperature(v[5]);
    if(flags&32)call.set_transition_length(l.transition);
    if(flags&64)call.set_color_brightness(v[6]);
    if(flags&256)call.set_cold_white(v[7]);
    if(flags&512)call.set_warm_white(v[8]);
    call.perform();return true;
   };
   discovered.emplace_back(std::move(f),[s](Field &v){
    const auto &x=s->remote_values;auto q=[](float z){return uint8_t(std::lround(std::isfinite(z)?std::clamp(z,0.0f,1.0f)*255:0));};
    float ct=x.get_color_temperature();auto t=uint16_t(std::lround(std::isfinite(ct)?std::clamp(ct,0.0f,65535.0f):0));
    v.light_state={uint8_t(x.get_color_mode()),uint8_t(x.is_on()),q(x.get_brightness()),q(x.get_color_brightness()),q(x.get_red()),q(x.get_green()),q(x.get_blue()),q(x.get_white()),q(x.get_cold_white()),q(x.get_warm_white()),uint8_t(t),uint8_t(t>>8)};v.value=float(x.is_on());
   },std::move(apply));
  }
#endif
#ifdef USE_COVER
  for(auto *s:App.get_covers()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Cover;
   if(!snapshot_.extended){ESP_LOGE(TAG,"Cover requires extended_catalog");return false;}
   auto traits=[](auto *c){auto t=c->get_traits();return uint8_t((t.get_is_assumed_state()?COVER_ASSUMED:0)|(t.get_supports_position()?COVER_POSITION:0)|(t.get_supports_tilt()?COVER_TILT:0)|(t.get_supports_stop()?COVER_STOP:0)|(t.get_supports_toggle()?COVER_TOGGLE:0)|(t.get_supports_stop_tilt()?COVER_STOP_TILT:0));};
   f.cover_traits=traits(s);const auto declared=f.cover_traits;
   EntityAdapter::Command apply=[s,traits,declared](const Control &command){const float v=command.argument;
    if(traits(s)!=declared||!cover_allowed(declared,v))return false;
    uint8_t flags,p,t;if(!cover_command(v,flags,p,t))return false;auto call=s->make_call();
    if(flags&CV_STOP)call.set_command_stop();
    if(flags&CV_STOP_TILT)call.set_command_stop_tilt();
    if(flags&CV_TOGGLE)call.set_command_toggle();
    if(flags&CV_POSITION)call.set_position(p/100.0f);
    if(flags&CV_TILT)call.set_tilt(t/100.0f);
    call.perform();return true;
   };
   discovered.emplace_back(std::move(f),[s,traits](Field &v){v.value=NAN;if(traits(s)!=v.cover_traits)return;auto op=uint8_t(s->current_operation);if(op<=2)v.value=pack24(cover_percent(s->position),(v.cover_traits&COVER_TILT)?cover_percent(s->tilt):255,op);},std::move(apply));
  }
#endif
#ifdef USE_FAN
  for(auto *s:App.get_fans()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Fan;
   if(!snapshot_.extended)return false;
   auto traits=[](auto *x,Field &v){auto t=x->get_traits();int count=t.supports_speed()?t.supported_speed_count():0;if(count<0||count>65535)return false;v.actuator_traits=(t.supports_oscillation()?FAN_OSC:0)|(t.supports_speed()?FAN_SPEED:0)|(t.supports_direction()?FAN_DIR:0);v.fan_speed_count=uint16_t(count);return fan_traits_valid(v);};
   if(!traits(s,f))return false;
   auto same=[traits](auto *x,const Field &v){Field live;return traits(x,live)&&live.actuator_traits==v.actuator_traits&&live.fan_speed_count==v.fan_speed_count;};
   EntityAdapter::Command apply=[s,f,same](const Control &c){if(!same(s,f)||!fan_allowed(f,c.argument))return false;uint8_t mask,flags;uint16_t speed;if(!fan_command(c.argument,mask,flags,speed))return false;auto call=s->make_call();if(mask&FN_ON)call.set_state(bool(flags&FN_ON));if(mask&FN_OSC)call.set_oscillating(bool(flags&FN_OSC));if(mask&FN_DIR)call.set_direction(fan::FanDirection(bool(flags&FN_DIR)));if(mask&FN_SPEED)call.set_speed(speed);call.perform();return true;};
   discovered.emplace_back(std::move(f),[s,same](Field &v){v.value=NAN;if(!same(s,v))return;int speed=(v.actuator_traits&FAN_SPEED)?s->speed:0;if(speed<0||speed>v.fan_speed_count)return;uint8_t flags=(s->state?1:0)|((v.actuator_traits&FAN_OSC)&&s->oscillating?2:0)|((v.actuator_traits&FAN_DIR)&&uint8_t(s->direction)==1?4:0);v.value=pack24(flags,uint8_t(speed),uint8_t(speed>>8));},std::move(apply));
  }
#endif
#ifdef USE_LOCK
  for(auto *s:App.get_locks()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Lock;
   if(!snapshot_.extended||s->traits.get_requires_code()){ESP_LOGE(TAG,"Lock requires extended catalog and must not require a PIN");return false;}
   auto traits=[](auto *x){return uint8_t((x->traits.get_assumed_state()?LOCK_ASSUMED:0)|(x->traits.get_supports_open()?LOCK_OPEN:0));};
   f.actuator_traits=traits(s);const auto declared=f.actuator_traits;
   EntityAdapter::Command apply=[s,traits,declared](const Control &c){if(s->traits.get_requires_code()||traits(s)!=declared||!lock_allowed(declared,c.argument))return false;if(c.argument==0)s->unlock();else if(c.argument==1)s->lock();else s->open();return true;};
   discovered.emplace_back(std::move(f),[s,traits](Field &v){v.value=NAN;if(s->traits.get_requires_code()||traits(s)!=v.actuator_traits)return;auto state=uint8_t(s->state);if(state&&state<=7)v.value=float(state);},std::move(apply));
  }
#endif
#ifdef USE_VALVE
  for(auto *s:App.get_valves()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Valve;
   if(!snapshot_.extended)return false;
   auto traits=[](auto *x){auto t=x->get_traits();return uint8_t((t.get_is_assumed_state()?VALVE_ASSUMED:0)|(t.get_supports_position()?VALVE_POSITION:0)|(t.get_supports_stop()?VALVE_STOP:0));};
   f.actuator_traits=traits(s);const auto declared=f.actuator_traits;
   EntityAdapter::Command apply=[s,traits,declared](const Control &c){if(traits(s)!=declared||!valve_allowed(declared,c.argument))return false;uint8_t flags,p,t;if(!cover_command(c.argument,flags,p,t))return false;auto call=s->make_call();if(flags==CV_STOP)call.set_command_stop();else call.set_position(p/100.0f);call.perform();return true;};
   discovered.emplace_back(std::move(f),[s,traits](Field &v){v.value=NAN;if(traits(s)!=v.actuator_traits)return;auto p=cover_percent(s->position),op=uint8_t(s->current_operation);if(p<=100&&op<=2)v.value=pack24(p,op,0);},std::move(apply));
  }
#endif
#ifdef USE_CLIMATE
  for(auto *s:App.get_climates()){
   Field f;if(!meta(s,f)||!allowed(f))continue;f.kind=EntityKind::Climate;
   if(!snapshot_.extended){ESP_LOGE(TAG,"Climate requires extended_catalog");return false;}
   auto traits=[](auto *x,Field &v){auto t=x->get_traits();v.climate_modes=0;for(uint8_t m=0;m<=6;m++)if(t.supports_mode(climate::ClimateMode(m)))v.climate_modes|=1u<<m;v.climate_flags=t.get_feature_flags()&39;v.climate_unit=uint8_t(t.get_temperature_unit());v.minimum=t.get_visual_min_temperature();v.maximum=t.get_visual_max_temperature();v.step=t.get_visual_target_temperature_step();v.climate_current_step=t.get_visual_current_temperature_step();};
   traits(s,f);if(!valid_climate_traits(f))return false;
   auto same=[traits](auto *x,const Field &v){Field live;traits(x,live);return live.climate_modes==v.climate_modes&&live.climate_flags==v.climate_flags&&live.climate_unit==v.climate_unit&&live.minimum==v.minimum&&live.maximum==v.maximum&&live.step==v.step&&live.climate_current_step==v.climate_current_step;};
   EntityAdapter::Command apply=[s,f,same](const Control &command){const auto &c=command.climate;
    if(!same(s,f)||!climate_allowed(f,c))return false;
    auto mode=(c.flags&CL_MODE)?c.mode:uint8_t(s->mode);if(mode==6&&(c.flags&14))return false;
    if(c.flags&(CL_LOW|CL_HIGH)){float lo=(c.flags&CL_LOW)?c.temps[1]:s->target_temperature_low,hi=(c.flags&CL_HIGH)?c.temps[2]:s->target_temperature_high;if(!std::isfinite(lo)||!std::isfinite(hi)||lo>hi)return false;}
    auto call=s->make_call();if(c.flags&CL_MODE)call.set_mode(climate::ClimateMode(c.mode));if(c.flags&CL_TARGET)call.set_target_temperature(c.temps[0]);if(c.flags&CL_LOW)call.set_target_temperature_low(c.temps[1]);if(c.flags&CL_HIGH)call.set_target_temperature_high(c.temps[2]);call.perform();return true;
   };
   discovered.emplace_back(std::move(f),[s,same](Field &v){v.climate_state={255};v.value=NAN;if(!same(s,v)||!s->has_state())return;bool dual=v.climate_flags&(CL_DUAL|CL_DUAL_REQUIRED);climate_set_state(v,uint8_t(s->mode),(v.climate_flags&CL_ACTION)?uint8_t(s->action):0,(v.climate_flags&CL_CURRENT)?s->current_temperature:NAN,dual?s->target_temperature_low:s->target_temperature,dual?s->target_temperature_high:NAN);if(!valid_climate_state(v)){v.climate_state={255};v.value=NAN;}},std::move(apply));
  }
#endif
  for(const auto &id:actuator_ids_)if(std::none_of(discovered.begin(),discovered.end(),[&](const auto &entry){return entry.field.id==id&&bool(entry.adapter.apply);})){ESP_LOGE(TAG,"Actuator not found or not public: %s",id.c_str());return false;}
  ESP_LOGI(TAG,"ACTUATOR_CATALOG exported=%u not_authorized=%u",unsigned(std::count_if(discovered.begin(),discovered.end(),[](const auto &entry){return bool(entry.adapter.apply);})),skipped);
  if(discovered.size()>MAX_ENTITIES){ESP_LOGE(TAG,"Entity catalog rejected: more than 32 entities; use exclude_entities or manual mapping");return false;}
  // Stable ordering is independent of ESPHome registration order.
  std::sort(discovered.begin(),discovered.end(),[](const auto &a,const auto &b){return a.field.id<b.field.id;});
  for(auto &entry:discovered){if(snapshot_.extended&&entry.field.kind!=EntityKind::Numeric)entry.field.state_class=0;adapters_.push_back(std::move(entry.adapter));snapshot_.fields.push_back(std::move(entry.field));}
 }
 const char *error=validate_catalog(snapshot_);
 if(error||adapters_.size()!=snapshot_.fields.size()||std::any_of(adapters_.begin(),adapters_.end(),[](const auto &a){return !a.read;})){
  ESP_LOGE(TAG,"Entity catalog rejected: %s. Use exclude_entities, shorter names or a manual sensors list.",error?error:"source count mismatch");return false;
 }
 // Verify binding direction after sorting: no writable entity may lack its
 // adapter and no read-only entity may have a command callback.
 for(size_t i=0;i<adapters_.size();++i){const auto *schema=entity_schema(snapshot_.fields[i].kind);if(!schema||bool(adapters_[i].apply)!=(schema->command!=Operation::None)){ESP_LOGE(TAG,"Entity adapter mismatch: %s",snapshot_.fields[i].id.c_str());return false;}}
 event_indices_.clear();
 for(size_t i=0;i<snapshot_.fields.size();++i){
  const auto &f=snapshot_.fields[i];
  if(event_updates_&&has_entity_state(f.kind)&&(event_default(f.kind)||event_thresholds_.count(f.id)||std::find(event_ids_.begin(),event_ids_.end(),f.id)!=event_ids_.end()))event_indices_.push_back(i);
 }
 for(const auto &id:event_ids_){
  auto it=std::find_if(snapshot_.fields.begin(),snapshot_.fields.end(),[&](const Field &f){return f.id==id&&has_entity_state(f.kind);});
  if(it==snapshot_.fields.end()){ESP_LOGE(TAG,"Event entity not exported or has no state: %s",id.c_str());return false;}
 }
 for(const auto &e:event_thresholds_){auto it=std::find_if(snapshot_.fields.begin(),snapshot_.fields.end(),[&](const Field &f){return f.id==e.first&&f.kind==EntityKind::Numeric;});if(it==snapshot_.fields.end()||!std::isfinite(e.second)||e.second<=0){ESP_LOGE(TAG,"Invalid numeric event threshold: %s",e.first.c_str());return false;}}
 if(gps_min_distance_>0){for(size_t i=0;i<snapshot_.fields.size();++i){const auto &f=snapshot_.fields[i];if(f.kind==EntityKind::Numeric&&f.id=="latitude")gps_lat_=i;if(f.kind==EntityKind::Numeric&&f.id=="longitude")gps_lon_=i;}if(gps_lat_==SIZE_MAX||gps_lon_==SIZE_MAX||event_thresholds_.count("latitude")||event_thresholds_.count("longitude")){ESP_LOGE(TAG,"GPS event threshold requires latitude/longitude and no individual coordinate thresholds");return false;}}
 ESP_LOGI(TAG,"EVENT_CATALOG enabled=%s count=%u min_interval_ms=%u",event_updates_?"yes":"no",unsigned(event_indices_.size()),unsigned(event_min_ms_));
 ESP_LOGI(TAG,"ENTITY_CATALOG mode=%s count=%u format=%s",auto_discovery_?"automatic":"manual",unsigned(adapters_.size()),snapshot_.extended?"extended":"legacy");
 Snapshot worst=snapshot_;for(auto &f:worst.fields)if(f.kind==EntityKind::Text){f.text.assign(MAX_TEXT_BYTES,'x');f.text_valid=true;}Bytes catalog_bytes;encode_modern(worst,catalog_bytes);catalog_max_parts_=(catalog_bytes.size()+CHUNK-1)/CHUNK;
 ESP_LOGI(TAG,"CATALOG_CAPACITY bytes=%u limit=%u fragments=%u",unsigned(catalog_bytes.size()),unsigned(snapshot_.extended?MAX_DESCRIPTOR:LEGACY_DESCRIPTOR),unsigned(catalog_max_parts_));
 for(const auto &f:snapshot_.fields)ESP_LOGI(TAG,"ENTITY_EXPORT id=%s name=%s unit=%s class=%s decimals=%u kind=%u",f.id.c_str(),f.name.c_str(),f.unit.c_str(),f.cls.c_str(),unsigned(f.decimals),unsigned(f.kind));
 return true;
}
void LoraApiNode::read_field(size_t i,Field &f,uint32_t now){
 adapters_[i].read(f);if(f.kind!=EntityKind::Numeric)return;
 const bool position=f.id=="latitude"||f.id=="longitude"||f.id=="altitude"||f.id=="speed"||f.id=="course";
 const bool gps_live=rmc_seen_&&uint32_t(now-last_rmc_)<5000;
 if(nmea_fix_guard_&&((position&&(!gps_live||!fix_valid_))||((f.id=="satellites"||f.id=="hdop")&&!gps_live)))f.value=NAN;
}
bool LoraApiNode::changed_event(uint32_t now){
 if(!event_updates_||(event_indices_.empty()&&gps_min_distance_<=0)||!seq_||force_full_||
    (discovery_enabled_&&!join_verified_)||migration_token_||channel_trial_||pending_channel_||
    !event_due(now,last_snapshot_start_,last_event_poll_,event_min_ms_))return false;
 last_event_poll_=now;
 if(gps_min_distance_>0){Field lat=snapshot_.fields[gps_lat_],lon=snapshot_.fields[gps_lon_];read_field(gps_lat_,lat,now);read_field(gps_lon_,lon,now);if(gps_changed(snapshot_.fields[gps_lat_].value,snapshot_.fields[gps_lon_].value,lat.value,lon.value,gps_min_distance_)){ESP_LOGD(TAG,"EVENT_UPDATE id=gps_position");return true;}}
 for(size_t i:event_indices_){
  if(gps_min_distance_>0&&(i==gps_lat_||i==gps_lon_))continue;
  Field current=snapshot_.fields[i];read_field(i,current,now);
  auto threshold=event_thresholds_.find(current.id);
  if(threshold!=event_thresholds_.end()?threshold_changed(snapshot_.fields[i],current,threshold->second):event_state_changed(snapshot_.fields[i],current)){
   ESP_LOGD(TAG,"EVENT_UPDATE id=%s",current.id.c_str());return true;
  }
 }
 return false;
}
bool LoraApiNode::execute_actuator(const Control &c){
 if(!discovery_enabled_||!join_verified_||migration_token_||channel_trial_||pending_channel_||c.sequence||c.schema!=schema_fingerprint(snapshot_)||c.value<0||size_t(c.value)>=snapshot_.fields.size())return false;
 const auto &f=snapshot_.fields[size_t(c.value)];
 const auto *schema=entity_schema(f.kind);
 if(!schema||schema->command==Operation::None||schema->command!=c.op)return false;
 const auto &adapter=adapters_[size_t(c.value)];return adapter.apply&&adapter.apply(c);
}
#ifdef USE_LAP_OTA_NODE
namespace {
// No configured node is allowed to leave an unowned PENDING_VERIFY image
// running indefinitely because ordinary component setup failed. With the
// application-controlled rollback bootloader, a restart without confirmation
// is itself a rejection; prefer the explicit rollback API when available.
void reject_unowned_pending_boot(){
 ota::Esp32BootBackend backend(true);const auto running=backend.running();
 if(!running||backend.state(running)!=ota::ImageState::Pending)return;
 ESP_LOGE(TAG,"Unowned pending OTA image; rejecting boot");
 if(backend.exclusive_policy()&&backend.rollback_ready())backend.rollback();
 esp_restart();
}
struct PendingBootSetupGuard {bool owned=false;~PendingBootSetupGuard(){if(!owned)reject_unowned_pending_boot();}};
}
#endif
void LoraApiNode::setup(){
#ifdef USE_LAP_OTA_NODE
 PendingBootSetupGuard ota_guard;
 // A build may include several nodes; only the configured owner may guard
 // the single ESP32 boot state. Validation prohibits multiple node owners.
 if(ota_board_.empty())ota_guard.owned=true;
#endif
 if(!prepare_catalog()){mark_failed();return;}
 if(!radio_||!radio_->is_ready()||esp_read_mac(mac_.data(),ESP_MAC_WIFI_STA)!=ESP_OK||!reserve_epoch("lora_api_node",boot_)||!control_key(key_,mac_,false,up_key_)){ESP_LOGE(TAG,"Cannot initialize radio identity/epoch/key");mark_failed();return;}
 if(!budget_.restore("lap_node_air",millis())){ESP_LOGE(TAG,"Cannot restore durable airtime budget");mark_failed();return;}
 ESP_LOGI(TAG,"Restored airtime debt: %u ms",unsigned(budget_.used));
 nvs_handle_t h;if(nvs_open("lap_node_cfg",NVS_READONLY,&h)==ESP_OK){uint32_t val=0;if(nvs_get_u32(h,"settings",&val)==ESP_OK){int32_t p=int32_t(val&255)-3;uint32_t t=val>>8;if(valid_operation(Operation::Power,p)&&p<=max_power_&&t>=MIN_INTERVAL&&t<=MAX_INTERVAL){power_=int8_t(p);interval_=t;}}nvs_close(h);}
 radio_->set_rx_start(true);radio_->set_pa_power(power_);radio_->configure();
 if(radio_->is_failed()){mark_failed();return;}
 next_snapshot_=millis()+15000;if(discovery_enabled_)restart_discovery(millis());ESP_LOGI(TAG,"Radio node 0.8.0-alpha17 ready, epoch %u, TX %d dBm, interval %u s",unsigned(boot_),int(power_),unsigned(interval_));
#ifdef USE_LAP_OTA_NODE
 setup_ota_deployment();
 if(ota_owner_){auto result=ota_owner_->state();ota_guard.owned=result==ota::BootResult::AwaitingHealth||result==ota::BootResult::Stable||result==ota::BootResult::Confirmed||result==ota::BootResult::RolledBack;}
#endif
}
#ifdef USE_LAP_OTA_NODE
void LoraApiNode::setup_ota_deployment(){
 using namespace lora_api_wire::ota;
 if(ota_board_.empty()||!ota_minimum_||!ota_health_||ota_owner_)return;
 Esp32OtaStorage slot;Esp32BootBackend boot(true);
 if(!boot.exclusive_policy()||!slot.open()||!slot.capacity()){
  ESP_LOGE(TAG,"LoRa OTA disabled: incompatible rollback or inactive slot");return;
 }
 Policy policy{ota_board_,mac_,ota_signing_key_,ota_minimum_,slot.capacity(),true};
 // The durable radio epoch was committed in setup before this call.
 // Derive a secret, domain-separated challenge; no dependence on RF RNG.
 uint64_t challenge=0;if(!ota_credential_.boot_challenge(mac_,boot_,key_,challenge)){ESP_LOGE(TAG,"LoRa OTA disabled: boot challenge unavailable");return;}
 ota_owner_=std::make_unique<Esp32DeviceOtaOwner<LoraApiNode,MbedTlsCrypto>>(*this,ota_crypto_,true,[]{esp_restart();});
 auto result=ota_owner_->attach(policy,millis(),challenge,[this](){return !is_failed()&&radio_&&!radio_->is_failed()&&join_verified_&&ota_health_();});
 ESP_LOGI(TAG,"LoRa OTA owner initialized, boot state %u (no receive lease)",unsigned(result));
}
bool LoraApiNode::provision_local_ota(){return ota_owner_&&ota_owner_->provision_missing()==lora_api_wire::ota::BootResult::Stable;}
bool LoraApiNode::authorize_local_ota(uint32_t duration,lora_api_wire::ota::AirtimeMode mode,bool activate){return ota_owner_&&ota_owner_->authorize_receive(millis(),duration,mode,activate);}
bool LoraApiNode::authorize_local_ota_recovery(){return ota_owner_&&ota_owner_->authorize_recovery(millis());}
void LoraApiNode::stop_local_ota(){if(ota_owner_)ota_owner_->stop();}
#endif
// Store interval and power together in one committed NVS value to avoid partially saved settings.
bool LoraApiNode::save_settings(int8_t power,uint32_t interval){nvs_handle_t h;if(nvs_open("lap_node_cfg",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_u32(h,"settings",(interval<<8)|uint32_t(int(power)+3));if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
bool LoraApiNode::set_airtime_override(bool enabled){
 if(enabled&&profile_!=2)return false;
 if(!budget_.set_override(enabled,millis()))return false;
 ESP_LOGW(TAG,"Laboratory airtime override %s",enabled?"enabled for up to 30 minutes":"disabled");
 if(enabled&&join_state_!=JoinState::Associated)join_due_=millis();
 return true;
}
void LoraApiNode::observe_nmea(const std::vector<uint8_t>& bytes){int fix=rmc_fix(bytes);if(fix<0)return;rmc_seen_=true;fix_valid_=fix==1;last_rmc_=millis();}
void LoraApiNode::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
 finish_tx();
 const bool trial=channel_trial_;
 if(trial)ESP_LOGD(TAG,"Trial RX %u kHz, %u bytes, RSSI %.1f SNR %.1f, sending=%u busy=%u",unsigned(active_channel_),unsigned(packet.size()),rssi,snr,unsigned(sending_),unsigned(tx_.busy()));
 if(is_failed()||sending_||tx_.busy()||passive_pending_){if(trial)ESP_LOGW(TAG,"Trial RX ignored: local TX in progress or failed component");return;}
 Header h;Key k;Bytes b;Control c;
 if(!parse_header(packet,h)||h.count!=1){if(trial)ESP_LOGW(TAG,"Trial RX ignored: header/fragment");return;}
 if(h.version==ota::OTA_VERSION){if(validate_ota_rx())ota_rx_.receive(association_,active_phy_,packet);return;}
 if(h.version==DISCOVERY_VERSION){if(join_state_==JoinState::Associated)receive_restart(packet);else receive_offer(packet);return;}
 if(h.version!=CONTROL_VERSION){if(trial)ESP_LOGD(TAG,"Trial RX ignored: not control");return;}
 if(discovery_enabled_){if(join_state_!=JoinState::Associated||!association_.gateway_matches(h)){if(trial)ESP_LOGW(TAG,"Trial RX rejected: session/peer");return;}k=association_.down;}
 else if(!control_key(key_,h.mac,true,k))return;
 if(!unseal(k,packet,h,b)||!decode_control(b,c)){if(trial)ESP_LOGW(TAG,"Trial RX rejected: authentication or control format");return;}
 if(trial)ESP_LOGD(TAG,"Trial control: seq %u, snapshot %u, local snapshot %u",unsigned(h.seq),unsigned(c.sequence),unsigned(seq_));
 // RX callbacks may run before the next loop() expiry check. Never accept
 // (or replay a cached success for) a command on an expired trial session.
 if(migration_committed_&&deadline_reached(millis(),migration_lease_)){restart_discovery(millis());return;}
 // Commands do not acknowledge telemetry. Keep their response cache separate.
 const bool immediate=c.sequence==0;
 auto &cached=immediate?command_receipt_:receipt_packet_;
 auto &pending=immediate?command_receipt_pending_:receipt_pending_;
 auto &due=immediate?command_receipt_due_:receipt_due_;
 auto decision=response_guard_.check(h,c,mac_,boot_,seq_);
 if(decision==SessionGuard::Decision::Reject){if(trial)ESP_LOGW(TAG,"Trial RX rejected: sequence/target guard");return;}
 if(decision==SessionGuard::Decision::Duplicate){if(!cached.empty()){pending=true;due=millis()+250;}return;}
 if(!immediate){if(!migration_token_)last_verified_phy_=active_phy_;if(channel_trial_&&!migration_token_){channel_trial_=false;ESP_LOGI(TAG,"Operating channel verified: %u kHz",unsigned(active_channel_));}waiting_=false;force_full_=false;acked_seq_=seq_;if(discovery_enabled_&&!join_verified_){join_verified_=true;ESP_LOGI(TAG,"LoRa network %s associated; first snapshot ACK verified",network_.c_str());}}uint8_t status=0;uint32_t now=millis();
 // Enforce local policy even if a trusted gateway requests more power than allowed.
 if(c.op==Operation::PowerTrial){
  if(!power_trial_enabled_||!immediate||!discovery_enabled_||!join_verified_||waiting_||sending_||pending_channel_||channel_trial_||migration_token_||passive_pending_||receipt_pending_||command_receipt_pending_||!tx_.ready(radio_)||!power_trial_.eligible(now,power_,c.value,max_power_))status=1;
  else {const auto old=power_;radio_->set_pa_power(int8_t(c.value));radio_->configure();if(radio_->is_failed()){mark_failed();return;}power_=int8_t(c.value);power_trial_.begin(now,old);}
 }
 else if(power_trial_.active&&(c.op==Operation::Power||c.op==Operation::Interval||c.op==Operation::Frequency||c.op==Operation::ChannelPrepare||c.op==Operation::ProfilePrepare||c.op==Operation::PassiveSurvey))status=1;
 else if(c.op==Operation::Power){int8_t p=int8_t(c.value);if(p>max_power_||(p!=power_&&!radio_idle(radio_)))status=1;else if(p!=power_&&!save_settings(p,interval_))status=1;else if(p!=power_){radio_->set_pa_power(p);radio_->configure();if(radio_->is_failed()){status=1;save_settings(power_,interval_);}else power_=p;}}
 else if(c.op==Operation::Interval){uint32_t t=uint32_t(c.value);if(t!=interval_&&!save_settings(power_,t))status=1;else{interval_=t;next_snapshot_=now+interval_*1000u;}}
 else if(c.op==Operation::Frequency){
  // Retune only after the authenticated receipt has actually left the radio.
  // A lost receipt leaves the gateway on the old channel; the trial expires
  // and the node returns to rendezvous rather than stranding itself.
  if(!immediate||!discovery_enabled_||!join_verified_||!active_phy_.fixed_modulation()||channel_trial_||pending_channel_||migration_token_||waiting_||!channel_allowed(uint32_t(c.value),channel_mask_))status=1;
  else if(uint32_t(c.value)!=active_channel_){pending_channel_=uint32_t(c.value);pending_phy_=Phy{};pending_phy_.khz=pending_channel_;}
 }
 else if((c.op==Operation::ChannelPrepare||c.op==Operation::ProfilePrepare)){
  // Prepare changes no radio setting. A subsequent commit must carry the same token.
  if(!immediate||!discovery_enabled_||!join_verified_||channel_trial_||pending_channel_||migration_committed_||!profile_allowed(operation_phy(c.op,c.value)))status=1;
  else {migration_token_=c.value;migration_lease_=now+CHANNEL_PREPARE_LEASE_MS+(c.op==Operation::ProfilePrepare?60000u:0u);migration_verified_=false;}
 }
 else if((c.op==Operation::ChannelCommit||c.op==Operation::ProfileCommit)){
  if(!immediate||!migration_token_||migration_token_!=c.value||migration_committed_||deadline_reached(now,migration_lease_)||!profile_allowed(operation_phy(c.op,c.value)))status=1;
  else {migration_committed_=true;migration_lease_=now+CHANNEL_TRIAL_LEASE_MS+(c.op==Operation::ProfileCommit?60000u:0u);pending_phy_=operation_phy(c.op,c.value);pending_channel_=pending_phy_.khz;}
 }
 else if((c.op==Operation::ChannelVerify||c.op==Operation::ProfileVerify)){
  if(!immediate||!migration_committed_||migration_token_!=c.value||!channel_trial_||active_phy_!=operation_phy(c.op,c.value))status=1;
  else migration_verified_=true;
 }
 else if((c.op==Operation::ChannelFinalize||c.op==Operation::ProfileFinalize)){
  if(!immediate||!migration_committed_||!migration_verified_||migration_token_!=c.value||active_phy_!=operation_phy(c.op,c.value))status=1;
  else {last_verified_phy_=active_phy_;migration_token_=0;migration_committed_=migration_verified_=channel_trial_=false;force_full_=true;
   // Stagger post-commit descriptors; do not contend with remaining finalization receipts.
   next_snapshot_=now+5000+20*retry_jitter(mac_,boot_,h.seq,0);ESP_LOGI(TAG,"Network profile finalized: %u kHz / SF%u / BW%.2f / CR4/%u / P%u",unsigned(active_channel_),unsigned(active_phy_.sf),double(active_phy_.bw),unsigned(active_phy_.cr),unsigned(active_phy_.preamble));}
 }
 else if(c.op==Operation::AirtimeOverride){if(!immediate||!set_airtime_override(c.value!=0))status=1;}
 else if(actuator_operation(c.op)){if(!immediate||!execute_actuator(c))status=1;else next_snapshot_=now+1000u;}
 else if(c.op==Operation::PassiveSurvey){if(!immediate||!passive_capable()||!join_verified_||waiting_||pending_channel_||channel_trial_||migration_token_||receipt_pending_||command_receipt_pending_)status=1;}
 else if(c.op==Operation::Snapshot){next_snapshot_=now+(immediate?1000u:10000u);}
 // Ping deliberately performs no mutation: its authenticated receipt is the response.
 if(control_seq_==UINT32_MAX){mark_failed();return;}
 Receipt r;r.target=h.mac;r.epoch=h.boot;r.sequence=h.seq;r.status=status;r.power=power_;r.interval=interval_;r.rssi=rssi;r.snr=snr;r.immediate=true;r.max_power=int8_t(max_power_);r.hardware_max=hardware_max_;r.profile=profile_;r.airtime=true;r.lab_override_allowed=budget_.lab_allowed();r.lab_override_active=budget_.override_active(now);budget_.remaining(now);r.airtime_used=budget_.used;r.airtime_limit=budget_.effective_limit(now);r.airtime_wait=(budget_.wait_ms(now,80)+999)/1000;
 Header reply{mac_,boot_,++control_seq_,0,1,CONTROL_VERSION};r.passive_capable=passive_capable();r.power_trial_capable=power_trial_enabled_&&discovery_enabled_;r.power_trial_active=power_trial_.active;cached.clear();
 if(c.op==Operation::PassiveSurvey&&!status){passive_receipt_=r;passive_header_=reply;passive_pending_=true;return;}
 auto raw=encode_receipt(r);
 if(seal(discovery_enabled_?association_.up:up_key_,reply,raw.data(),raw.size(),cached)){due=millis()+250;pending=true;}
 ESP_LOGD(TAG,"%s %u command %u result %u, TX %d dBm",immediate?"Immediate":"Snapshot ACK",unsigned(h.seq),unsigned(c.op),unsigned(status),int(power_));
}
// A new search invalidates old session keys and all pending receipts. Do not
// reuse an old challenge or allow standalone commands before a new association.
void LoraApiNode::restart_discovery(uint32_t now){
 ota_tx_.invalidate();
 if(!scan_discovery_&&active_phy_!=Phy{})channel_recover_=true;
 // Prefer the last confirmed PHY when recovering an established SCAN session.
 scan_restore_=scan_discovery_&&join_state_==JoinState::Associated&&profile_allowed(last_verified_phy_);
 if(scan_restore_)scan_preferred_retries_=2;
 scan_advance_=false;
 pending_channel_=0;channel_switch_ready_=false;channel_trial_=false;
 migration_token_=0;migration_committed_=migration_verified_=false;join_handoff_=0;
 association_={};response_guard_={};join_verified_=false;join_state_=JoinState::Search;join_packet_.clear();
 sending_=waiting_=receipt_pending_=command_receipt_pending_=false;
 receipt_packet_.clear();command_receipt_.clear();passive_pending_=false;force_full_=true;acked_seq_=0;
 join_due_=now+1000+retry_jitter(mac_,boot_,control_seq_,0);
 ESP_LOGI(TAG,"Searching LoRa network %s; mode %s, current %u kHz",network_.c_str(),scan_discovery_?"SCAN":"RENDEZVOUS",unsigned(active_channel_));
}
// Only a newer authenticated epoch of the currently associated gateway can
// invalidate this session. A beacon never installs keys or changes the PHY.
void LoraApiNode::receive_restart(const Bytes &packet){
 if(!discovery_enabled_||!association_.valid)return;
 Header h;Key k;Bytes raw;JoinMessage m;
 if(!parse_header(packet,h)||h.version!=DISCOVERY_VERSION||h.count!=1||
    h.mac!=association_.offer.mac||h.boot<=association_.offer.boot||
    !discovery_key(key_,h.mac,true,k)||!unseal(k,packet,h,raw)||!decode_join(raw,m)||
    m.kind!=JoinKind::Restart||m.network!=network_||m.scan!=scan_discovery_||
    m.profile.phy()!=(scan_discovery_?active_phy_:Phy{}))return;
 ESP_LOGI(TAG,"Authenticated gateway restart: epoch %u -> %u; rediscovering",unsigned(association_.offer.boot),unsigned(h.boot));
 restart_discovery(millis()+8*retry_jitter(mac_,boot_,h.seq,1));
}
void LoraApiNode::receive_offer(const Bytes &packet){
 if(!discovery_enabled_||join_state_!=JoinState::WaitOffer)return;
 Header h;Key k;Bytes raw;JoinMessage m;
 if(!parse_header(packet,h)||h.version!=DISCOVERY_VERSION||h.count!=1||
    !discovery_key(key_,h.mac,true,k)||!unseal(k,packet,h,raw)||!decode_join(raw,m)||
    m.kind!=JoinKind::Offer||m.network!=network_||m.scan!=scan_discovery_||m.profile.phy()!=(scan_discovery_?active_phy_:Phy{})||!refers_to(m,request_header_))return;
 if(m.operating_khz&&!m.operating_phy.valid(channel_mask_))return;
 if(!association_.derive(key_,request_header_,h,network_))return;
 join_handoff_=m.operating_khz;handoff_phy_=m.operating_phy;
 if(control_seq_==UINT32_MAX){mark_failed();return;}
 JoinMessage confirm;confirm.kind=JoinKind::Confirm;confirm.network=network_;
 confirm.target=h.mac;confirm.epoch=h.boot;confirm.sequence=h.seq;confirm.scan=scan_discovery_;if(confirm.scan)confirm.profile.set_phy(active_phy_);
 Header reply{mac_,boot_,++control_seq_,0,1,DISCOVERY_VERSION};raw=encode_join(confirm);
 if(!seal(association_.up,reply,raw.data(),raw.size(),join_packet_)){restart_discovery(millis());return;}
 join_state_=JoinState::Confirm;join_due_=millis()+250;
 ESP_LOGI(TAG,"Authenticated gateway offer, epoch %u, channel %u kHz verified",unsigned(h.boot),unsigned(active_channel_));
}
void LoraApiNode::pump_discovery(uint32_t now){
 if(int32_t(now-join_due_)<0)return;
 if(join_state_==JoinState::WaitOffer){
  // Retry the last confirmed PHY with independent jitter before the full sweep.
  const bool retry_preferred=scan_discovery_&&scan_preferred_retries_&&active_phy_==last_verified_phy_;
  if(retry_preferred)--scan_preferred_retries_;
  restart_discovery(now+((!scan_discovery_||retry_preferred)?1000+20*retry_jitter(mac_,boot_,control_seq_,1):0));
  scan_advance_=scan_discovery_&&!retry_preferred;return;
 }
 if(!tx_.ready(radio_))return;
 if(join_state_==JoinState::Search&&join_packet_.empty()){
  if(scan_advance_){
   auto next=next_scan_phy(active_phy_,channel_mask_,scan_presets_);
   if(!next.khz||!tune(next)){join_due_=now+1000;return;}
   active_channel_=next.khz;scan_advance_=false;ESP_LOGD(TAG,"Discovery scan: %u kHz SF%u BW%.2f CR4/%u P%u",unsigned(active_channel_),unsigned(next.sf),double(next.bw),unsigned(next.cr),unsigned(next.preamble));
  }
  if(control_seq_==UINT32_MAX){mark_failed();return;}
  request_header_={mac_,boot_,++control_seq_,0,1,DISCOVERY_VERSION};
  JoinMessage req;req.network=network_;req.scan=scan_discovery_;if(req.scan)req.profile.set_phy(active_phy_);auto raw=encode_join(req);Key k;
  if(!discovery_key(key_,mac_,false,k)||!seal(k,request_header_,raw.data(),raw.size(),join_packet_)){mark_failed();return;}
 }
 if(!budget_.reserve(now,join_packet_.size())){
  if(!budget_block_logged_||uint32_t(now-last_budget_log_)>=60000u){last_budget_log_=now;budget_block_logged_=true;ESP_LOGW(TAG,"Discovery TX deferred: airtime %u/%u ms; estimated wait %u s (or NVS unavailable)",unsigned(budget_.used),unsigned(budget_.effective_limit(now)),unsigned((budget_.wait_ms(now,join_packet_.size())+999)/1000));}
  join_due_=now+15000;return;
 }
 budget_block_logged_=false;
 if(tx_.start(radio_,join_packet_)){tx_kind_=join_state_==JoinState::Confirm?TxKind::JoinConfirm:TxKind::JoinRequest;finish_tx();}
 else join_due_=now+100;
}
// Start ACK timing only after the actual end of the last fragment, not after TX admission.
bool LoraApiNode::arm_installed_report(const ota::BootHealthIdentity &identity){
 if(!identity.valid()||installed_report_)return false;
 auto session=arm_ota_rx([this,identity](auto &secure,const auto &m){
  if(!installed_report_||uint32_t(millis()-installed_report_at_)>=ota::InstalledClient::DEADLINE_MS)return;
  ota::OtaMessage reply;Bytes frame;if(ota::installed_response(m,identity,reply)&&secure.send(reply,frame))stage_ota_tx(frame,ota::AirtimeMode::Normal,millis());
 });
 if(!session)return false;
 installed_report_=true;installed_report_at_=millis();return true;
}
bool LoraApiNode::begin_boot_health(const ota::Manifest &candidate,uint64_t challenge){
 if(boot_health_.active()||!challenge||candidate.target!=mac_)return false;
 auto identity=ota::BootHealthIdentity::from(candidate);if(!identity.valid())return false;
 auto session=arm_ota_rx([this](auto &secure,const auto &m){boot_health_.accept(secure,m,millis());});
 if(!session)return false;
 if(!boot_health_.begin(std::move(session),identity,challenge,millis())){disarm_ota_rx();return false;}return true;
}
uint64_t LoraApiNode::boot_health_association(){
 return boot_health_.active()&&validate_ota_rx()?boot_health_.association():0;
}
bool LoraApiNode::arm_remote_activation(const ota::BootHealthIdentity &identity,std::function<void()> action){
 if(!action||!boot_activation_ready()||!activation_.arm(identity,millis()))return false;
 auto session=arm_ota_rx([this](auto &,const auto &m){activation_.accept(m,millis());});
 if(!session){activation_.reset();return false;}activation_action_=std::move(action);return true;
}
bool LoraApiNode::boot_activation_ready(){return !ota_rx_.armed()&&activation_idle();}
bool LoraApiNode::activation_idle(){
 return !is_failed()&&radio_&&join_verified_&&join_state_==JoinState::Associated&&(!packed_cleanup_||activation_.pending())&&tx_.ready(radio_)&&!ota_tx_.pending()&&!sending_&&!waiting_&&!receipt_pending_&&!command_receipt_pending_&&!channel_trial_&&!migration_token_&&!pending_channel_&&!passive_pending_&&!power_trial_.active;
}
ota::BootProof LoraApiNode::poll_boot_health(){
 if(!boot_health_.active()||!validate_ota_rx())return {};
 auto now=millis();if(boot_health_.expired(now)){disarm_ota_rx();return {};}
 auto proof=boot_health_.proof(now);if(proof.challenge)return proof;
 if(!ota_tx_.pending()&&ota_tx_.state()!=ota::TxSlotState::Started){Bytes frame;if(boot_health_.prepare(now,frame)&&stage_ota_tx(frame,ota::AirtimeMode::Normal,now))boot_health_.queued();}
 return {};
}
lora_api_wire::ota::LocalOtaRxRoute::SessionHandle LoraApiNode::arm_ota_rx(lora_api_wire::ota::LocalOtaRxRoute::Handler handler){
 if(is_failed()||!discovery_enabled_||!join_verified_||join_state_!=JoinState::Associated||channel_trial_||migration_token_||pending_channel_||passive_pending_||power_trial_.active)return nullptr;
 return ota_rx_.arm(association_,active_phy_,std::move(handler),[&](auto &s){return ota_credential_.bind(association_,key_,s);});
}
bool LoraApiNode::validate_ota_rx(){
 if(!ota_rx_.armed())return false;
 if(!discovery_enabled_||!join_verified_||join_state_!=JoinState::Associated||channel_trial_||migration_token_||pending_channel_||passive_pending_||power_trial_.active||!ota_rx_.validate(association_,active_phy_)){disarm_ota_rx();return false;}return true;
}
bool LoraApiNode::stage_ota_tx(const lora_api_wire::Bytes &packet,lora_api_wire::ota::AirtimeMode mode,uint32_t now){
 if(mode==lora_api_wire::ota::AirtimeMode::Fast&&!budget_.fast_allowed(channel_mask_))return false;
 if(is_failed()||!discovery_enabled_||!join_verified_||join_state_!=JoinState::Associated||channel_trial_||migration_token_||pending_channel_||passive_pending_||power_trial_.active)return false;
 return ota_tx_.offer(packet,association_,active_phy_,false,mode,now);
}
void LoraApiNode::pump_ota_tx(uint32_t now){
 if(!ota_tx_.pending())return;
 if(!discovery_enabled_||!join_verified_||join_state_!=JoinState::Associated||channel_trial_||migration_token_||pending_channel_||passive_pending_||power_trial_.active){ota_tx_.invalidate();return;}
 const bool ordinary=sending_||waiting_||receipt_pending_||command_receipt_pending_||deadline_reached(now,next_snapshot_);
 if(ota_tx_.pump(now,association_,active_phy_,channel_mask_,ordinary,budget_,tx_,radio_)){tx_kind_=TxKind::Ota;finish_tx();}
}
void LoraApiNode::finish_tx(){
 int result;if(!tx_.take(result))return;
 const auto kind=tx_kind_;tx_kind_=TxKind::None;
 if(kind==TxKind::Ota)ota_tx_.complete(result);
 if(kind==TxKind::JoinRequest){
  join_packet_.clear();if(result!=0){restart_discovery(millis()+14000);return;}
  join_state_=JoinState::WaitOffer;join_due_=millis()+(scan_discovery_?5000+2*(std::max(phy_airtime_ms(100,active_phy_),airtime_ms(100))-airtime_ms(100)):2500);
 }else if(kind==TxKind::JoinConfirm){
  join_packet_.clear();if(result!=0){restart_discovery(millis()+14000);return;}
  // The first session-encrypted descriptor and its ACK complete the proof
  // that the gateway actually received our confirmation.
  join_state_=JoinState::Associated;next_snapshot_=millis()+500;
  if(join_handoff_&&handoff_phy_!=active_phy_){pending_phy_=handoff_phy_;pending_channel_=join_handoff_;channel_switch_ready_=true;switch_due_=millis()+500;}join_handoff_=0;
  ESP_LOGI(TAG,"Join confirmation sent; awaiting first snapshot ACK");
 }else if(kind==TxKind::Snapshot){
  ESP_LOGD(TAG,"Snapshot %u part %u/%u radio result %d",unsigned(seq_),unsigned(part_+1),unsigned(count_),result);
  ++part_;if(part_>=count_){sending_=false;waiting_=true;ack_deadline_=millis()+8500+std::max(phy_airtime_ms(54,active_phy_),airtime_ms(54))-airtime_ms(54);}else next_part_=millis()+2000;
 }else if(kind==TxKind::CommandReceipt){ESP_LOGD(TAG,"Command receipt radio result %d",result);
   if(pending_channel_){if(result==0){channel_switch_ready_=true;switch_due_=millis()+500;}else if(!migration_committed_)pending_channel_=0;}
 }
 else if(kind==TxKind::Receipt){ESP_LOGD(TAG,"Receipt radio result %d",result);}
}
bool LoraApiNode::tune(const Phy &p){if(!p.valid(channel_mask_)||!tune_phy(radio_,p))return false;active_phy_=p;ota_tx_.invalidate();budget_.phy=p;return true;}
bool LoraApiNode::pump_channel(uint32_t now){
 if(migration_token_&&!migration_committed_&&deadline_reached(now,migration_lease_))migration_token_=0;
 if(migration_committed_&&deadline_reached(now,migration_lease_)){restart_discovery(now);return true;}
 if(migration_committed_&&channel_trial_&&!migration_verified_&&trial_rearm_due_&&deadline_reached(now,trial_rearm_due_)&&tx_.ready(radio_)){
  trial_rearm_due_=0;
  if(!tune(active_phy_)){restart_discovery(now);return true;}
  ESP_LOGW(TAG,"Trial VERIFY absent; radio reconfigured on %u kHz",unsigned(active_channel_));
 }
 if(channel_trial_&&deadline_reached(now,channel_deadline_)){ESP_LOGW(TAG,"Channel trial expired; restarting %s discovery",scan_discovery_?"SCAN":"RENDEZVOUS");restart_discovery(now);}
 if(scan_restore_){
  if(!tx_.ready(radio_))return true;
  if(!tune(last_verified_phy_)){ESP_LOGE(TAG,"SCAN recovery retune failed");return true;}
  active_channel_=last_verified_phy_.khz;scan_restore_=false;return true;
 }
 if(channel_recover_){
  if(!tx_.ready(radio_))return true;
  if(!tune(Phy{})){ESP_LOGE(TAG,"Bootstrap retune failed");return true;}
  active_channel_=BOOTSTRAP_KHZ;channel_recover_=false;return true;
 }
 if(!channel_switch_ready_)return false;
 if(!deadline_reached(now,switch_due_)||!tx_.ready(radio_))return true;
 if(!tune(pending_phy_)){restart_discovery(now);channel_recover_=!scan_discovery_;return true;}
 active_channel_=pending_channel_;pending_channel_=0;channel_switch_ready_=false;
 channel_trial_=true;channel_deadline_=migration_committed_?migration_lease_:now+(catalog_max_parts_>LEGACY_CHUNKS?CHANNEL_TRIAL_LEASE_MS:MIGRATION_TRIAL_MS);trial_rearm_due_=now+8000;
 waiting_=sending_=receipt_pending_=command_receipt_pending_=false;force_full_=true;
 next_snapshot_=now+1500;ESP_LOGI(TAG,"Testing operating PHY %u kHz / SF%u / BW%.2f / CR4/%u / P%u",unsigned(active_channel_),unsigned(active_phy_.sf),double(active_phy_.bw),unsigned(active_phy_.cr),unsigned(active_phy_.preamble));return true;
}
void LoraApiNode::run_passive_survey(){
 passive_pending_=false;auto result=passive_sweep(radio_,passive_busy_,passive_dio_,active_phy_,passive_receipt_.passive_bins);
 if(result==PassiveResult::RestoreFailed){ESP_LOGE(TAG,"Passive survey restore failed; transport disabled until restart");mark_failed();return;}
 passive_receipt_.status=result==PassiveResult::Complete?0:1;passive_receipt_.passive_report=result==PassiveResult::Complete;
 auto raw=encode_receipt(passive_receipt_);command_receipt_.clear();
 if(seal(association_.up,passive_header_,raw.data(),raw.size(),command_receipt_)){command_receipt_due_=millis()+250;command_receipt_pending_=true;}
}
void LoraApiNode::loop(){
 finish_tx();
 if(local_boot_tick_)local_boot_tick_(millis());
#ifdef USE_LAP_OTA_NODE
 if(ota_owner_){auto state=ota_owner_->state();if(state==ota::BootResult::Fault||state==ota::BootResult::Blocked||state==ota::BootResult::Missing||state==ota::BootResult::Rejected||state==ota::BootResult::RollbackRequested)reject_unowned_pending_boot();}
#endif
 if(installed_report_&&uint32_t(millis()-installed_report_at_)>=ota::InstalledClient::DEADLINE_MS)end_installed_report();
 if(is_failed()||tx_.busy())return;
 uint32_t now=millis();
 validate_ota_rx();ota_tx_.expire(now);
 if(activation_.active()){
  if(!activation_.live(now))end_remote_activation();
  else if(activation_.pending()&&activation_idle()){
   auto action=std::move(activation_action_);disarm_ota_rx();if(action)action();return;
  }
 }
 budget_.refresh(now);
 if(!power_trial_.active&&power_trial_.used&&uint32_t(now-power_trial_.started)>=PowerTrial::COOLDOWN_MS)power_trial_.used=false;
 if(power_trial_.active&&(power_trial_.expired(now)||!join_verified_)){
  if(!tx_.ready(radio_))return;
  radio_->set_pa_power(power_trial_.baseline);radio_->configure();if(radio_->is_failed()){mark_failed();return;}
  power_=power_trial_.baseline;power_trial_.finish();command_receipt_.clear();receipt_packet_.clear();command_receipt_pending_=receipt_pending_=false;
  // Never reuse a receipt advertising the expired power. Schedule a fresh snapshot.
  force_full_=true;next_snapshot_=now+1000;ESP_LOGI(TAG,"Temporary TX trial reverted to %d dBm",int(power_));
 }
 if(passive_pending_){run_passive_survey();return;}
 if(pump_channel(now))return;
 if(discovery_enabled_&&join_state_!=JoinState::Associated){pump_discovery(now);return;}
 // A receipt takes priority over new telemetry. Never transmit from the receive callback.
 if(command_receipt_pending_&&int32_t(now-command_receipt_due_)>=0){
  if(!tx_.ready(radio_)){if(uint32_t(now-command_receipt_due_)>8000u){command_receipt_pending_=false;if(!migration_committed_)pending_channel_=0;ESP_LOGW(TAG,"Command receipt radio unavailable");}return;}
  if(!budget_.reserve(now,command_receipt_.size())){command_receipt_pending_=false;if(!migration_committed_)pending_channel_=0;ESP_LOGW(TAG,"Command receipt duty budget exhausted; command may already be applied");return;}
  if(tx_.start(radio_,command_receipt_)){command_receipt_pending_=false;tx_kind_=TxKind::CommandReceipt;finish_tx();}else command_receipt_due_=now+100;
  return;
 }
 if(receipt_pending_&&int32_t(now-receipt_due_)>=0){
  if(!tx_.ready(radio_)){if(uint32_t(now-receipt_due_)>8000u){receipt_pending_=false;ESP_LOGW(TAG,"Receipt radio unavailable");}return;}
  if(!budget_.reserve(now,receipt_packet_.size())){receipt_pending_=false;ESP_LOGW(TAG,"Receipt duty budget exhausted");return;}
  if(tx_.start(radio_,receipt_packet_)){receipt_pending_=false;tx_kind_=TxKind::Receipt;finish_tx();}else receipt_due_=now+100;
  return;
 }
 if(receipt_pending_||command_receipt_pending_)return;
 // A committed peer waits on the candidate channel for directed verification.
 // No spontaneous snapshots can interfere with other peers still committing.
 if(migration_committed_)return;
 if(waiting_&&int32_t(now-ack_deadline_)>=0){waiting_=false;if(retry_<2){++retry_;
  if(channel_trial_&&retry_==1&&radio_idle(radio_)){
   // Legacy configure() resets the chip and re-enters continuous RX. Retry once
   // without changing keys or frequency; this is a recovery attempt, not proof of an RF fault.
   if(!tune(active_phy_)){restart_discovery(now);return;}
   ESP_LOGW(TAG,"Trial ACK absent; radio reconfigured on %u kHz",unsigned(active_channel_));
  }
  part_=0;sending_=true;next_part_=now+((traffic_spacing_&&discovery_enabled_&&join_verified_&&!channel_trial_)?snapshot_retry_spacing(mac_,boot_,seq_,retry_,active_phy_,HEADER+TAG_SIZE+std::min(CHUNK,payload_.size())):retry_jitter(mac_,boot_,seq_,retry_));ESP_LOGW(TAG,"Snapshot %u ACK timeout; retry %u",unsigned(seq_),retry_);}else {ESP_LOGW(TAG,"Snapshot %u unacknowledged; next transmission includes descriptor",unsigned(seq_));force_full_=true;next_snapshot_=now+15000;if(discovery_enabled_){restart_discovery(now);return;}}}
 const bool periodic=int32_t(now-next_snapshot_)>=0;
 if(!sending_&&!waiting_&&!receipt_pending_&&!command_receipt_pending_&&(periodic||changed_event(now))){
  const bool delta_mode=delta_updates_&&snapshot_.extended&&discovery_enabled_&&join_verified_;
  const bool may_delta=delta_mode&&!periodic&&!force_full_&&acked_seq_&&acked_seq_==seq_;
  // Keep the periodic all-state refresh independent of early delta traffic.
  // Preserve the legacy cadence when delta is disabled.
  if(periodic||!delta_mode||force_full_){const auto period=interval_*1000u;
   next_snapshot_=now+((traffic_spacing_&&discovery_enabled_&&!channel_trial_&&!migration_token_)?telemetry_spacing(period,mac_,boot_,seq_):period);
  }
  Snapshot base;if(may_delta)base=snapshot_;
  last_snapshot_start_=now;if(seq_==UINT32_MAX){mark_failed();return;}++seq_;retry_=0;receipt_packet_.clear();
  // Read ESPHome states once and freeze the payload for all retransmissions.
  for(size_t i=0;i<adapters_.size();i++)read_field(i,snapshot_.fields[i],now);
  const bool descriptor=force_full_||seq_%10==1;
  if(!(descriptor?encode_modern(snapshot_,payload_):encode_values(snapshot_,payload_))){force_full_=true;ESP_LOGE(TAG,"Snapshot too large or invalid");return;}
  // Compare complete on-air costs, not just uncompressed byte counts.
  const size_t original_size=payload_.size();
  const bool compression=adaptive_compression_&&discovery_enabled_;
  if(compression)optimize_snapshot(payload_,active_phy_);
  if(may_delta&&!descriptor){Bytes delta;uint32_t mask=0;if(encode_delta(base,snapshot_,acked_seq_,delta,mask)){
    if(compression)optimize_snapshot(delta,active_phy_);
    if(snapshot_airtime(delta.size(),active_phy_)<snapshot_airtime(payload_.size(),active_phy_)||
       (snapshot_airtime(delta.size(),active_phy_)==snapshot_airtime(payload_.size(),active_phy_)&&delta.size()<payload_.size())){
      ESP_LOGD(TAG,"DELTA_TX seq=%u base=%u mask=%08x bytes=%u full=%u",unsigned(seq_),unsigned(acked_seq_),unsigned(mask),unsigned(delta.size()),unsigned(original_size));payload_=std::move(delta);
    }
  }}
  if(is_compressed(payload_))ESP_LOGD(TAG,"COMPRESS_TX seq=%u bytes=%u decoded=%u",unsigned(seq_),unsigned(payload_.size()),unsigned(payload_[2])|(unsigned(payload_[3])<<8));
  part_=0;count_=(payload_.size()+CHUNK-1)/CHUNK;sending_=true;next_part_=now;
 }
 if(!sending_){pump_ota_tx(now);return;}
 if(int32_t(now-next_part_)<0)return;
 if(!tx_.ready(radio_)){if(uint32_t(now-next_part_)>8000u){sending_=false;force_full_=true;next_snapshot_=now+15000;ESP_LOGW(TAG,"Snapshot deferred: radio unavailable");}return;}
 // Do not begin a large descriptor when the complete attempt cannot fit the
 // current rolling-hour budget. Each fragment still needs a durable reservation.
 if(part_==0&&count_>LEGACY_CHUNKS){
  uint32_t cost=0;for(size_t off=0;off<payload_.size();off+=CHUNK)cost+=phy_airtime_ms(HEADER+TAG_SIZE+std::min(CHUNK,payload_.size()-off),active_phy_);
  budget_.expire(now);const auto cap=(!discovery_enabled_||join_verified_)?budget_.telemetry_limit(now):budget_.effective_limit(now);
  if(cost>cap||budget_.used>cap-cost){sending_=false;force_full_=true;next_snapshot_=now+interval_*1000u;ESP_LOGW(TAG,"Large snapshot deferred: airtime budget insufficient for complete attempt (%u ms)",unsigned(cost));return;}
 }
 size_t off=part_*CHUNK,len=std::min(CHUNK,payload_.size()-off);Header h{mac_,boot_,seq_,uint8_t(part_),uint8_t(count_)};Bytes packet;
 if(discovery_enabled_)h.version=ASSOCIATED_VERSION;
 if(!seal(discovery_enabled_?association_.data:key_,h,payload_.data()+off,len,packet)){ESP_LOGE(TAG,"Encryption failed");sending_=false;force_full_=true;return;}
 if(!budget_.reserve(now,packet.size(),!discovery_enabled_||join_verified_)){ESP_LOGW(TAG,"Snapshot deferred: telemetry airtime limit or NVS unavailable");sending_=false;force_full_=true;next_snapshot_=now+interval_*1000u;return;}
 if(tx_.start(radio_,packet)){tx_kind_=TxKind::Snapshot;finish_tx();}else next_part_=now+100;
}
void LoraApiNode::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Node 0.8.0-alpha17: %s (%u entities), snapshot every %us, acknowledged; TX cap %d dBm, hardware ceiling %u dBm, duty budget %u ms/h",snapshot_.name.c_str(),unsigned(adapters_.size()),unsigned(interval_),max_power_,unsigned(hardware_max_),unsigned(budget_.limit_ms));ESP_LOGCONFIG(TAG,"TX backend: %s; durable airtime",RadioTx::mode());ESP_LOGCONFIG(TAG,"Radio discovery: %s; mode %s; network %s",discovery_enabled_?"enabled":"legacy",scan_discovery_?"SCAN":"RENDEZVOUS",network_.c_str());}
}
