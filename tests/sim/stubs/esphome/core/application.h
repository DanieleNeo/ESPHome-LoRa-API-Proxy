#pragma once
#include "esphome/components/sensor/sensor.h"
#include <vector>
#include "esphome/components/fan/fan.h"
#include "esphome/components/lock/lock.h"
#include "esphome/components/valve/valve.h"
#include "esphome/components/light/light_state.h"
#include "esphome/components/cover/cover.h"
#include "esphome/components/climate/climate.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/button/button.h"
#include "esphome/components/number/number.h"
#include "esphome/components/select/select.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/text_sensor/text_sensor.h"
namespace esphome {
struct Application {
 std::vector<fan::Fan*> fans;const auto &get_fans()const{return fans;}
 std::vector<lock::Lock*> locks;const auto &get_locks()const{return locks;}
 std::vector<valve::Valve*> valves;const auto &get_valves()const{return valves;}
 std::vector<climate::Climate*> climates;const auto &get_climates()const{return climates;}
 std::vector<cover::Cover*> covers;const auto &get_covers()const{return covers;}
 std::vector<light::LightState*> lights;const auto &get_lights()const{return lights;}
 std::vector<select::Select*> selects;const auto &get_selects()const{return selects;}
 std::vector<switch_::Switch*> switches;std::vector<button::Button*> buttons;std::vector<number::Number*> numbers;
 const auto &get_switches()const{return switches;}const auto &get_buttons()const{return buttons;}const auto &get_numbers()const{return numbers;}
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
