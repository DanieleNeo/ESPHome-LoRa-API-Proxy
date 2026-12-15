#pragma once
#include <cstdint>
namespace esphome {namespace setup_priority {constexpr float LATE=-100,AFTER_WIFI=200;} class Component {public:virtual void setup(){} virtual void loop(){} virtual void dump_config(){} virtual void on_shutdown(){} virtual float get_setup_priority() const {return 0;} bool is_failed() const{return failed_;} bool is_ready() const{return !failed_;} void mark_failed(){failed_=true;} private:bool failed_=false; };}
