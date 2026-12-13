#pragma once
#include "esphome/components/sensor/sensor.h"
#include <vector>
namespace esphome {
struct Application {
 std::vector<sensor::Sensor*> sensors;
 std::string name="auto-node",friendly="Auto node";
 const auto &get_sensors()const{return sensors;}
 const std::string &get_name()const{return name;}
 const std::string &get_friendly_name()const{return friendly;}
};
inline Application App;
}
