#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::switch_ {class Switch:public sensor::Sensor {public:virtual ~Switch()=default;void control(bool v){write_state(v);} protected:virtual void write_state(bool)=0;};}
