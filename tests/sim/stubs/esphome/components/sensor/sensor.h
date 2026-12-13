#pragma once
#include <array>
#include <string>
#include <cstdio>
#include <cstdint>
namespace esphome {
inline constexpr size_t OBJECT_ID_MAX_LEN=128, ENTITY_NAME_BUF_SIZE=121, MAX_DEVICE_CLASS_LENGTH=48, MAX_ICON_LENGTH=64;
namespace sensor {
struct Sensor {
 bool has_state();float state=0;
 std::string object_id,name,unit,device_class,icon;
 uint8_t category=0,state_class=1;
 bool internal=false,disabled=false,valid=true;
 int8_t decimals=0;
 bool is_internal()const{return internal;}
 bool is_disabled_by_default()const{return disabled;}
 size_t write_object_id_to(char *buf,size_t len)const{return std::snprintf(buf,len,"%s",object_id.c_str());}
 size_t write_name_to(char *buf,size_t len)const{return std::snprintf(buf,len,"%s",name.c_str());}
 const std::string &get_unit_of_measurement_ref()const{return unit;}
 const char *get_device_class_to(std::array<char,MAX_DEVICE_CLASS_LENGTH>&)const{return device_class.empty()?nullptr:device_class.c_str();}
 int8_t get_accuracy_decimals()const{return decimals;}
 uint8_t get_entity_category()const{return category;}
 uint8_t get_state_class()const{return state_class;}
 const char *get_icon_to(std::array<char,MAX_ICON_LENGTH>&)const{return icon.c_str();}
};
}}
