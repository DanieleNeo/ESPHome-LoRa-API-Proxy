#pragma once
#include "esphome/core/component.h"
#include "esphome/components/sensor/sensor.h"
#include "esphome/components/sx126x/sx126x.h"
#include "esphome/components/lora_api_wire/crypto.h"
#include "nmea_fix.h"
namespace esphome::lora_api_node {
class LoraApiNode : public Component {
 public:
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_identity(const std::string &n,const std::string &f){snapshot_.name=n;snapshot_.friendly=f;}
  void set_key_byte(unsigned i,uint8_t v){if(i<key_.size())key_[i]=v;}
  void add_sensor(sensor::Sensor *s,const std::string &id,const std::string &name,const std::string &unit,const std::string &cls,unsigned decimals){sources_.push_back(s);snapshot_.fields.push_back({id,name,unit,cls,uint8_t(decimals),NAN});}
  void observe_nmea(const std::vector<uint8_t>& bytes);
  float get_setup_priority() const override{return setup_priority::LATE;}
  void setup() override;void loop() override;void dump_config() override;
 protected:
  sx126x::SX126x *radio_=nullptr;lora_api_wire::Key key_{};lora_api_wire::Snapshot snapshot_;lora_api_wire::Mac mac_{};std::vector<sensor::Sensor*> sources_;lora_api_wire::Bytes payload_;uint32_t boot_=0,seq_=0,next_snapshot_=0,next_part_=0;size_t part_=0,count_=0;bool sending_=false,fix_valid_=false,rmc_seen_=false;uint32_t last_rmc_=0;
};
}
