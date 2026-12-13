#pragma once
#include "esphome/components/sensor/sensor.h"
#include <optional>
#include <vector>
#include <algorithm>
namespace esphome::select {
class Select:public sensor::Sensor {
 public:
  size_t published=static_cast<size_t>(-1);
  std::vector<std::string> options;
  size_t size()const{return options.size();}
  const char *option_at(size_t i)const{return options.at(i).c_str();}
  std::optional<size_t> active_index()const{return published<size()?std::optional<size_t>(published):std::nullopt;}
  void publish_state(const std::string &state){publish_state(state.c_str());}
  void publish_state(const char *state){auto it=std::find(options.begin(),options.end(),state);if(it!=options.end())publish_state(size_t(it-options.begin()));}
  void publish_state(size_t i){published=i;}
  struct Call{Select *s;std::string value;Call &set_option(const std::string &v){value=v;return *this;}void perform(){auto it=std::find(s->options.begin(),s->options.end(),value);if(it!=s->options.end())s->control(size_t(it-s->options.begin()));}};
  Call make_call(){return {this,{}};}
 protected:virtual void control(size_t)=0;
};
}
