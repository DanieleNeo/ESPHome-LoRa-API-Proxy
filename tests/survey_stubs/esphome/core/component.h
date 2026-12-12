#pragma once
namespace esphome {namespace setup_priority {constexpr float LATE=-100;} class Component {bool failed_=false;public:virtual void setup(){}virtual void loop(){}virtual void dump_config(){}virtual float get_setup_priority() const{return 0;}bool is_failed() const{return failed_;}void mark_failed(){failed_=true;}};}
