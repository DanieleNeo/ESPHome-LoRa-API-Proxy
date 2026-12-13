#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::text_sensor {class TextSensor : public sensor::Sensor {public:std::string published,state;bool has_state()const{return valid;}void publish_state(const std::string &value){published=state=value;valid=true;};};}
