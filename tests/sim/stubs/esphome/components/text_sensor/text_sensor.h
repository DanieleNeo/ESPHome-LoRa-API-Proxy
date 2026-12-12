#pragma once
#include <string>
namespace esphome::text_sensor {class TextSensor {public:std::string published;void publish_state(const std::string &value){published=value;};};}
