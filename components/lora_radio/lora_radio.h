#pragma once
#include "esphome/core/component.h"
#include "esphome/components/sx126x/sx126x.h"
#include "profile.h"
#include "esphome/components/number/number.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include <string>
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
  float desired_frequency() const{return desired_.frequency_khz/1000.0f;}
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
  Profile active_,desired_;
  int cap_=10,initial_power_=10;
  bool ready_=false,saved_=false;
  std::array<number::Number*,6> controls_{};
  text_sensor::TextSensor *status_sensor_=nullptr,*active_sensor_=nullptr;
  std::string error_;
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
class ProfileButton final : public button::Button {
 public:
  ProfileButton(LoraRadio *parent,unsigned index):parent_(parent),index_(index){}
 protected:
  void press_action() override {parent_->press(index_);}
  LoraRadio *parent_;unsigned index_;
};
}
