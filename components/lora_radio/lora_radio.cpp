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
  if(gateway_){candidate_channel_=gateway_->active_channel();auto p=gateway_->active_phy();desired_.sf=p.sf;desired_.bandwidth_khz=p.bw;desired_.cr=p.cr;desired_.preamble=p.preamble;}
  // ESPHome also accepts string and pointer states; explicitly select index zero.
  if(member_select_)member_select_->publish_state(size_t{0});
  if(member_action_sensor_)member_action_sensor_->publish_state("Idle - No membership action");
  publish_controls();
}
void LoraRadio::dump_config(){ESP_LOGCONFIG(TAG,"LoRa Radio 0.5.1-rc4: %s; %s",active_profile().c_str(),status().c_str());}
void LoraRadio::stage(Profile p){if(!ready_)return;if(!p.valid(cap_)){error_="Invalid bootstrap profile or TX limit; change rejected";return;}desired_=p;saved_=false;error_.clear();}
void LoraRadio::stage_frequency(float x){
 // Legacy optional Number routes through the same validated gateway request.
 if(!gateway_||gateway_->migrating()||!std::isfinite(x)||x<868.09f||x>868.51f)return;
 auto khz=uint32_t(std::lround(x*1000));
 if(gateway_->request_channel(khz)){candidate_channel_=khz;last_migrating_=gateway_->migrating();}
}
void LoraRadio::stage_bandwidth(float x){if(x==125||x==250)desired_.bandwidth_khz=uint16_t(x); }
void LoraRadio::stage_sf(float x){if(!std::isfinite(x)||x<7||x>9||std::floor(x)!=x)return;auto p=desired_;p.sf=uint8_t(x);desired_=p;}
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
  if(!apply_local(backend_,local,active_,cap_)){error_="Radio configuration failed";return;}
  saved_=persist();error_=saved_?"":"NVS save failed; TX power applied but not persisted";
  ESP_LOGI(TAG,"%s",status().c_str());
}
void LoraRadio::restore_defaults(){if(!ready_)return;stage_power(initial_power_);save_and_apply();}
std::string LoraRadio::active_profile() const {
  if(!backend_.ready())return "Radio not ready";
  char b[96];std::snprintf(b,sizeof(b),"%lu kHz / SF%u / BW%u / CR4/%u / P%u / %d dBm",
    (unsigned long)(gateway_?gateway_->active_channel():active_.frequency_khz),unsigned(gateway_?gateway_->active_phy().sf:active_.sf),unsigned(gateway_?gateway_->active_phy().bw:active_.bandwidth_khz),unsigned(gateway_?gateway_->active_phy().cr:active_.cr),unsigned(gateway_?gateway_->active_phy().preamble:active_.preamble),int(active_.power));return b;
}
std::string LoraRadio::status() const {
  if(!error_.empty())return error_;
  if(!ready_)return "Initializing";
  if(gateway_){auto p=gateway_->active_phy();if(desired_.sf!=p.sf||desired_.bandwidth_khz!=p.bw||desired_.cr!=p.cr||desired_.preamble!=p.preamble)return "Modulation staged; apply modulation profile";}
  if(!saved_)return "Local TX power not saved";
  return "Active profile saved";
}
void LoraRadio::publish_controls(){
  const float values[]={candidate_channel_/1000.0f,desired_bandwidth(),desired_sf(),desired_cr(),desired_preamble(),desired_power()};
  for(unsigned i=0;i<controls_.size();i++)if(controls_[i])controls_[i]->publish_state(values[i]);
  if(channel_select_){size_t option=0;for(auto f:lora_api_wire::OPERATING_CHANNELS){if(!lora_api_wire::channel_allowed(f,channel_mask_))continue;if(f==candidate_channel_){channel_select_->publish_state(option);break;}++option;}}
  if(status_sensor_)status_sensor_->publish_state(status());
  if(active_sensor_)active_sensor_->publish_state(active_profile());
}
void LoraRadio::control(unsigned index,float value){
  if(index<5&&gateway_&&gateway_->migrating()){publish_controls();return;}
  switch(index){
    case 0:stage_frequency(value);break; case 1:stage_bandwidth(value);break;
    case 2:stage_sf(value);break; case 3:stage_cr(value);break;
    case 4:stage_preamble(value);break;case 5:stage_power(value);break;
    default:return;
  }
  publish_controls();
}
void LoraRadio::choose_channel(size_t index){
  // Only an explicit Select control action initiates migration. Publishing the
  // state during setup, recovery or a completed transaction never calls control().
  // Do not queue another frequency change while a transaction is in progress.
  if(!gateway_ || gateway_->migrating()){publish_controls();return;}
  for(auto f:lora_api_wire::OPERATING_CHANNELS){
    if(!lora_api_wire::channel_allowed(f,channel_mask_))continue;
    if(index--!=0)continue;
    // Selecting the current operating channel is a no-op (no TX or NVS write).
    if(f==gateway_->active_channel()){
      candidate_channel_=f;publish_controls();return;
    }
    candidate_channel_=f;
    // The gateway remains the sole owner of the coordinated migration. If it
    // rejects the request (offline node, busy queue, etc.), restore the UI.
    if(!gateway_->request_channel(f))candidate_channel_=gateway_->active_channel();
    last_migrating_=gateway_->migrating();
    publish_controls();return;
  }
  publish_controls();
}
void LoraRadio::choose_member(size_t index){
 selected_member_=0;selected_member_mac_.clear();
 if(gateway_&&index>0&&index<=8){auto mac=gateway_->member_identity(index-1);if(!mac.empty()){selected_member_=unsigned(index);selected_member_mac_=mac;}}
 if(member_select_)member_select_->publish_state(selected_member_);
 if(member_action_sensor_)member_action_sensor_->publish_state(selected_member_?"Selected "+selected_member_mac_+"; press Forget offline member to confirm":"No member selected");
}
void LoraRadio::loop(){
  auto now=millis();if(uint32_t(now-last_publish_)<250)return;last_publish_=now;
  auto migration=gateway_?gateway_->migration_status():"Gateway not linked";
  auto active=active_profile();
  if(gateway_&&members_sensor_){auto members=gateway_->membership_summary();if(members!=last_members_){last_members_=members;members_sensor_->publish_state(members);}}
  const bool migrating=gateway_&&gateway_->migrating();
  // The selector is a proposal while editing, but must reflect the actual channel
  // after a completed or aborted transaction, including automatic recovery.
  const bool recovered=migration!=last_migration_&&migration.find("Recovered on ")==0;
  if(gateway_&&!migrating&&(last_migrating_||recovered)){candidate_channel_=gateway_->active_channel();auto p=gateway_->active_phy();desired_.sf=p.sf;desired_.bandwidth_khz=p.bw;desired_.cr=p.cr;desired_.preamble=p.preamble;publish_controls();}
  last_migrating_=migrating;
  if(migration!=last_migration_){last_migration_=migration;if(migration_sensor_)migration_sensor_->publish_state(migration);}
  if(active!=last_active_){last_active_=active;if(active_sensor_)active_sensor_->publish_state(active);}
}
void LoraRadio::press(unsigned index){
  if(index==0)save_and_apply();else if(index==1)restore_defaults();
  else if(index==2||index==3){if(gateway_){
    if(index==2)gateway_->request_channel(candidate_channel_);else gateway_->request_profile(lora_api_wire::Phy{});
    last_migrating_=gateway_->migrating();
    if(!last_migrating_)candidate_channel_=gateway_->active_channel();
  }}
  else if(index==5){if(gateway_&&!gateway_->migrating()){auto p=gateway_->active_phy();p.bw=desired_.bandwidth_khz;p.sf=desired_.sf;p.cr=desired_.cr;p.preamble=desired_.preamble;gateway_->request_profile(p);last_migrating_=gateway_->migrating();if(!last_migrating_){p=gateway_->active_phy();desired_.bandwidth_khz=p.bw;desired_.sf=p.sf;desired_.cr=p.cr;desired_.preamble=p.preamble;}}}
  else if(index==4){
    const bool match=gateway_&&selected_member_&&gateway_->member_identity(selected_member_-1)==selected_member_mac_;
    const bool ok=match&&gateway_->forget_node(selected_member_-1);
    selected_member_=0;selected_member_mac_.clear();if(member_select_)member_select_->publish_state(size_t{0});
    if(member_action_sensor_)member_action_sensor_->publish_state(ok?"Offline member forgotten":"Removal rejected: select a registered offline member; radio must be idle");
  }
  else return;
  publish_controls();
}
}
