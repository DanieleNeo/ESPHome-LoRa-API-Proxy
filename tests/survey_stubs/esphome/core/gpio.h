#pragma once
namespace esphome {class GPIOPin {public:bool value=false;void setup(){}bool digital_read(){return value;}void digital_write(bool v){value=v;}};}
