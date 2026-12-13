#pragma once
#include "esphome/core/component.h"
#include "esphome/components/sx126x/sx126x.h"
#include "profile.h"
#include "esphome/components/lora_api_wire/channel.h"
#include "esphome/components/number/number.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include <string>
#include "esphome/components/select/select.h"
namespace esphome::lora_api_gateway {class LoraApiGateway;}
namespace esphome::lora_radio_ctrl {
class NativeBackend final : public RadioBackend {
 public:
  void bind(sx126x::SX126x *radio){radio_=radio;}
  bool configure_power(int8_t power) override;
  bool ready() const{return radio_ && radio_->is_ready();}
 protected:
  sx126x::SX126x *radio_=nullptr;
};
class LoraRadio : public Component {
 public:
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void add_lab_channel(uint32_t f){channel_mask_.add_lab(f);}
  void set_gateway(lora_api_gateway::LoraApiGateway *g){gateway_=g;}
  void set_channel_select(select::Select *s){channel_select_=s;}
  void set_migration_sensor(text_sensor::TextSensor *s){migration_sensor_=s;}
  void choose_channel(size_t index);
  void choose_member(size_t index);
  void set_member_select(select::Select *s){member_select_=s;}
  void set_members_sensor(text_sensor::TextSensor *s){members_sensor_=s;}
  void set_airtime_sensor(text_sensor::TextSensor *s){airtime_sensor_=s;}
  void set_member_action_sensor(text_sensor::TextSensor *s){member_action_sensor_=s;}
  void loop() override;
  void set_radio(sx126x::SX126x *radio){backend_.bind(radio);}
  void set_max_power(int cap){cap_=cap;}
  void set_initial_power(int power){initial_power_=power;}
  void set_control(unsigned index,number::Number *n){if(index<controls_.size())controls_[index]=n;}
  void set_status_sensor(text_sensor::TextSensor *s){status_sensor_=s;}
  void set_active_sensor(text_sensor::TextSensor *s){active_sensor_=s;}
  void control(unsigned index,float value);
  void press(unsigned index);
  void publish_controls();
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override{return setup_priority::LATE;}
  float desired_frequency() const{return candidate_channel_/1000.0f;}
  float desired_bandwidth() const{return desired_.bandwidth_khz;}
  float desired_sf() const{return desired_.sf;}
  float desired_cr() const{return desired_.cr;}
  float desired_preamble() const{return desired_.preamble;}
  float desired_power() const{return desired_.power;}
  float active_power() const{return active_.power;}
  std::string active_profile() const;
  std::string status() const;
  void stage_frequency(float value);
  void stage_bandwidth(float value);
  void stage_sf(float value);
  void stage_cr(float value);
  void stage_preamble(float value);
  void stage_power(float value);
  void save_and_apply();
  void restore_defaults();
 protected:
  NativeBackend backend_;
  lora_api_gateway::LoraApiGateway *gateway_=nullptr;
  select::Select *channel_select_=nullptr,*member_select_=nullptr;
  text_sensor::TextSensor *members_sensor_=nullptr,*member_action_sensor_=nullptr;
  std::string last_members_,selected_member_mac_;
  unsigned selected_member_=0;
  text_sensor::TextSensor *migration_sensor_=nullptr;
  std::string last_migration_,last_active_,last_airtime_;
  text_sensor::TextSensor *airtime_sensor_=nullptr;
  uint32_t last_airtime_publish_=0;
  lora_api_wire::ChannelPlan channel_mask_=0x3ff;
  uint32_t candidate_channel_=868300, last_publish_=0;
  Profile active_,desired_;
  int cap_=10,initial_power_=10;
  bool ready_=false,saved_=false,last_migrating_=false;
  std::array<number::Number*,6> controls_{};
  text_sensor::TextSensor *status_sensor_=nullptr,*active_sensor_=nullptr;
  std::string error_;
  lora_api_wire::Phy proposed_phy() const;
  void sync_proposal();
  void settle_proposal();
  void apply_network_profile();
  void stage(Profile p);
  bool persist();
};
class ProfileNumber final : public number::Number {
 public:
  ProfileNumber(LoraRadio *parent,unsigned index):parent_(parent),index_(index){}
 protected:
  void control(float value) override {parent_->control(index_,value);}
  LoraRadio *parent_;unsigned index_;
};
class ProfileChannel final : public select::Select {
 public:
  explicit ProfileChannel(LoraRadio *parent):parent_(parent){}
 protected:
  void control(size_t index) override {parent_->choose_channel(index);}
  LoraRadio *parent_;
};
class ProfileMember final : public select::Select {
 public:
  explicit ProfileMember(LoraRadio *parent):parent_(parent){}
 protected:
  void control(size_t index) override {parent_->choose_member(index);}
  LoraRadio *parent_;
};
class ProfileButton final : public button::Button {
 public:
  ProfileButton(LoraRadio *parent,unsigned index):parent_(parent),index_(index){}
 protected:
  void press_action() override {parent_->press(index_);}
  LoraRadio *parent_;unsigned index_;
};
}
