#pragma once
#include "esphome/components/sensor/sensor.h"
#include <vector>
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
namespace esphome {
struct Application {
 std::vector<sensor::Sensor*> sensors;
 std::vector<binary_sensor::BinarySensor*> binary_sensors;
 std::vector<text_sensor::TextSensor*> text_sensors;
 const auto &get_binary_sensors()const{return binary_sensors;}
 const auto &get_text_sensors()const{return text_sensors;}
 std::string name="auto-node",friendly="Auto node";
 const auto &get_sensors()const{return sensors;}
 const std::string &get_name()const{return name;}
 const std::string &get_friendly_name()const{return friendly;}
};
inline Application App;
}
