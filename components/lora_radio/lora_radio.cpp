#include "lora_radio.h"
#include "esphome/components/lora_api_gateway/lora_api_gateway.h"
#include "esphome/components/lora_api_wire/channel.h"
#include "esphome/components/lora_api_wire/radio_tx.h"
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include <nvs.h>
#include <cstdio>
#include <algorithm>
namespace esphome::lora_radio_ctrl {
static const char *const TAG="lora_radio";
static constexpr char NS[]="lora_radio";
bool NativeBackend::configure_power(int8_t power){
  if(!lora_api_wire::radio_idle(radio_)) return false;
  // 2026.11 native driver applies setters only via configure() (chip reset).
  radio_->set_pa_power(power);
  radio_->configure();
  return !radio_->is_failed();
}
void LoraRadio::setup(){
  // The gateway owns the committed PHY; this legacy record owns local TX power only.
  active_.power=initial_power_;desired_=active_;
  nvs_handle_t h; StoredProfile data{};
  if(nvs_open(NS,NVS_READONLY,&h)==ESP_OK){
    size_t size=data.size();
    if(nvs_get_blob(h,"profile",data.data(),&size)==ESP_OK && size==data.size() && decode(data,cap_,desired_)) saved_=true;
    nvs_close(h);
  }
  ready_=backend_.ready();
  desired_.frequency_khz=active_.frequency_khz;desired_.bandwidth_khz=active_.bandwidth_khz;desired_.sf=active_.sf;desired_.cr=active_.cr;desired_.preamble=active_.preamble;
  if(!ready_ || !apply_local(backend_,desired_,active_,cap_)){error_="Radio configuration failed";ESP_LOGE(TAG,"%s",error_.c_str());}
  if(gateway_)gateway_->observe_local_power(error_.empty()?int(active_.power):127);
  if(gateway_){candidate_channel_=gateway_->active_channel();auto p=gateway_->active_phy();desired_.sf=p.sf;desired_.bandwidth_khz=p.bw;desired_.cr=p.cr;desired_.preamble=p.preamble;}
  // ESPHome also accepts string and pointer states; explicitly select index zero.
  if(member_select_)member_select_->publish_state(size_t{0});
  if(member_action_sensor_)member_action_sensor_->publish_state("Idle - No membership action");
  publish_controls();
}
void LoraRadio::dump_config(){ESP_LOGCONFIG(TAG,"LoRa Radio 0.8.0-alpha16: %s; %s",active_profile().c_str(),status().c_str());}
void LoraRadio::stage(Profile p){if(!ready_)return;if(!p.valid(cap_)){error_="Invalid bootstrap profile or TX limit; change rejected";return;}desired_=p;saved_=false;error_.clear();}
void LoraRadio::stage_frequency(float x){
 // The optional legacy Number stages the same candidate as the Select.
 if(!gateway_||gateway_->migrating()||!std::isfinite(x)||x<863.0f||x>870.0f)return;
 auto khz=uint32_t(std::lround(x*1000));
 if(lora_api_wire::channel_allowed(khz,channel_mask_)){candidate_channel_=khz;error_.clear();}
}
void LoraRadio::stage_bandwidth(float x){const int i=lora_api_wire::bw_index(x);if(i>=0)desired_.bandwidth_khz=lora_api_wire::LORA_BW_KHZ[i];else error_="Unsupported LoRa bandwidth"; }
void LoraRadio::stage_sf(float x){if(!std::isfinite(x)||x<6||x>12||std::floor(x)!=x)return;auto p=desired_;p.sf=uint8_t(x);desired_=p;}
void LoraRadio::stage_cr(float x){if(!std::isfinite(x)||x<5||x>8||std::floor(x)!=x)return;auto p=desired_;p.cr=uint8_t(x);desired_=p;}
void LoraRadio::stage_preamble(float x){if(!std::isfinite(x)||x<8||x>32||std::floor(x)!=x)return;auto p=desired_;p.preamble=uint8_t(x);desired_=p;}
void LoraRadio::stage_power(float x){if(!std::isfinite(x)||x<-3||x>cap_||std::floor(x)!=x)return;desired_.power=int8_t(x);saved_=false;error_.clear();}
bool LoraRadio::persist(){
  nvs_handle_t h;if(nvs_open(NS,NVS_READWRITE,&h)!=ESP_OK)return false;
  Profile local;local.power=desired_.power;auto b=encode(local);auto e=nvs_set_blob(h,"profile",b.data(),b.size());
  if(e==ESP_OK)e=nvs_commit(h);
  nvs_close(h);
  return e==ESP_OK;
}
// Only local TX power is safe to apply unilaterally; modulation uses the group transaction.
void LoraRadio::save_and_apply(){
  if(gateway_&&!gateway_->can_apply_local_power()){error_="Radio transaction in progress; retry";return;}
  if(!ready_||!backend_.ready()||desired_.power<-3||desired_.power>cap_){error_="Radio not ready or profile invalid";return;}
  Profile local;local.power=desired_.power;
  if(!apply_local(backend_,local,active_,cap_)){if(gateway_)gateway_->observe_local_power(127);error_="Radio configuration failed";return;}
  if(gateway_)gateway_->observe_local_power(active_.power);
  saved_=persist();error_=saved_?"":"NVS save failed; TX power applied but not persisted";
  ESP_LOGI(TAG,"%s",status().c_str());
}
void LoraRadio::restore_defaults(){if(!ready_)return;stage_power(initial_power_);save_and_apply();}
std::string LoraRadio::active_profile() const {
  if(!backend_.ready())return "Radio not ready";
  char b[96];std::snprintf(b,sizeof(b),"%lu kHz / SF%u / BW%.2f / CR4/%u / P%u / %d dBm",
    (unsigned long)(gateway_?gateway_->active_channel():active_.frequency_khz),unsigned(gateway_?gateway_->active_phy().sf:active_.sf),double(gateway_?gateway_->active_phy().bw:active_.bandwidth_khz),unsigned(gateway_?gateway_->active_phy().cr:active_.cr),unsigned(gateway_?gateway_->active_phy().preamble:active_.preamble),int(active_.power));return b;
}
std::string LoraRadio::status() const {
  if(!error_.empty())return error_;
  if(!ready_)return "Initializing";
  if(gateway_){if(gateway_->migrating())return "Network profile migration in progress";auto p=proposed_phy();if(!p.valid(channel_mask_))return "Invalid PHY: nominal band, preamble or 3.5 s frame limit";if(!gateway_->profile_allowed(p))return "Profile outside configured SCAN catalog";if(p!=gateway_->active_phy())return "Network profile staged; apply network profile";}
  if(!saved_)return "Local TX power not saved";
  return "Active profile saved";
}
void LoraRadio::publish_controls(){
  const float values[]={candidate_channel_/1000.0f,desired_bandwidth(),desired_sf(),desired_cr(),desired_preamble(),desired_power()};
  for(unsigned i=0;i<controls_.size();i++)if(controls_[i])controls_[i]->publish_state(values[i]);
  if(channel_select_){size_t option=0;for(auto f:lora_api_wire::plan_channels(channel_mask_)){if(!lora_api_wire::channel_allowed(f,channel_mask_))continue;if(f==candidate_channel_){channel_select_->publish_state(option);break;}++option;}}
  if(status_sensor_)status_sensor_->publish_state(status());
  if(active_sensor_)active_sensor_->publish_state(active_profile());
}
void LoraRadio::control(unsigned index,float value){
  settle_proposal();
  if(index<5&&gateway_&&gateway_->migrating()){publish_controls();return;}
  if(index<5)error_.clear();
  switch(index){
    case 0:stage_frequency(value);break; case 1:stage_bandwidth(value);break;
    case 2:stage_sf(value);break; case 3:stage_cr(value);break;
    case 4:stage_preamble(value);break;case 5:stage_power(value);break;
    default:return;
  }
  publish_controls();
}
void LoraRadio::choose_channel(size_t index){
  settle_proposal();
  // Changing the Select is purely local: no TX, retune or NVS write.
  if(!gateway_ || gateway_->migrating()){publish_controls();return;}
  for(auto f:lora_api_wire::plan_channels(channel_mask_)){
    if(!lora_api_wire::channel_allowed(f,channel_mask_))continue;
    if(index--!=0)continue;
    candidate_channel_=f;error_.clear();publish_controls();return;
  }
  publish_controls();
}
lora_api_wire::Phy LoraRadio::proposed_phy() const {
  return {candidate_channel_,desired_.bandwidth_khz,desired_.sf,desired_.cr,desired_.preamble};
}
void LoraRadio::sync_proposal(){
  if(!gateway_)return;
  const auto p=gateway_->active_phy();candidate_channel_=p.khz;
  desired_.bandwidth_khz=p.bw;desired_.sf=p.sf;desired_.cr=p.cr;desired_.preamble=p.preamble;
}
void LoraRadio::settle_proposal(){
  // An HA action can arrive between gateway completion and the next UI poll.
  if(gateway_&&last_migrating_&&!gateway_->migrating()){sync_proposal();error_.clear();last_migrating_=false;}
}
void LoraRadio::apply_network_profile(){
  if(!gateway_||gateway_->migrating())return;
  error_.clear();
  const auto p=proposed_phy();
  // Leave invalid drafts editable; an admitted transaction owns its immutable target.
  if(!gateway_->request_profile(p)){error_=gateway_->migration_status();return;}
  last_migrating_=gateway_->migrating();
  if(!last_migrating_)sync_proposal();
}
void LoraRadio::choose_member(size_t index){
 selected_member_=0;selected_member_mac_.clear();
 if(gateway_&&index>0&&index<=8){auto mac=gateway_->member_identity(index-1);if(!mac.empty()){selected_member_=unsigned(index);selected_member_mac_=mac;}}
 if(member_select_)member_select_->publish_state(selected_member_);
 if(member_action_sensor_)member_action_sensor_->publish_state(selected_member_?"Selected "+selected_member_mac_+"; press Forget offline member to confirm":"No member selected");
}
void LoraRadio::loop(){
  auto now=millis();if(uint32_t(now-last_publish_)<250)return;last_publish_=now;
  if(gateway_&&airtime_sensor_&&(last_airtime_.empty()||uint32_t(now-last_airtime_publish_)>=10000u)){
    last_airtime_publish_=now;auto value=gateway_->airtime_status(now);
    if(value!=last_airtime_){last_airtime_=value;airtime_sensor_->publish_state(value);}
  }
  auto migration=gateway_?gateway_->migration_status():"Gateway not linked";
  auto active=active_profile();
  if(gateway_&&members_sensor_){auto members=gateway_->membership_summary();if(members!=last_members_){last_members_=members;members_sensor_->publish_state(members);}}
  const bool migrating=gateway_&&gateway_->migrating();
  // The selector is a proposal while editing, but must reflect the actual channel
  // after a completed or aborted transaction, including automatic recovery.
  const bool recovered=migration!=last_migration_&&migration.find("Recovered on ")==0;
  if(gateway_&&!migrating&&(last_migrating_||recovered)){sync_proposal();error_.clear();publish_controls();}
  last_migrating_=migrating;
  if(migration!=last_migration_){last_migration_=migration;if(migration_sensor_)migration_sensor_->publish_state(migration);}
  if(active!=last_active_){last_active_=active;if(active_sensor_)active_sensor_->publish_state(active);}
}
void LoraRadio::press(unsigned index){
  settle_proposal();
  if(index==0)save_and_apply();else if(index==1)restore_defaults();
  else if(index==2||index==5)apply_network_profile(); // Legacy YAML Apply alias uses the same transaction.
  else if(index==3){if(gateway_&&!gateway_->migrating()){
    const lora_api_wire::Phy p{};error_.clear();
    candidate_channel_=p.khz;desired_.bandwidth_khz=p.bw;desired_.sf=p.sf;desired_.cr=p.cr;desired_.preamble=p.preamble;
    apply_network_profile();
  }}
  else if(index==4){
    const bool match=gateway_&&selected_member_&&gateway_->member_identity(selected_member_-1)==selected_member_mac_;
    const bool ok=match&&gateway_->forget_node(selected_member_-1);
    selected_member_=0;selected_member_mac_.clear();if(member_select_)member_select_->publish_state(size_t{0});
    if(member_action_sensor_)member_action_sensor_->publish_state(ok?"Offline member forgotten":"Removal rejected: select a registered offline member; radio must be idle");
  }
  else if(index==6||index==7){if(gateway_){if(!gateway_->set_airtime_override(index==6))error_="Laboratory override denied";else error_.clear();}}
  else return;
  publish_controls();
}
}
