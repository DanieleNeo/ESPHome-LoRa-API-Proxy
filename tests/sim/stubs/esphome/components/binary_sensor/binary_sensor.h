#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::binary_sensor {class BinarySensor : public sensor::Sensor {public:bool state=false;bool has_state()const{return valid;}};}
