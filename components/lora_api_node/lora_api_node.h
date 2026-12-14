#pragma once
#include "esphome/core/component.h"
#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#else
namespace esphome::sensor {class Sensor;}
#endif
#include <functional>
#include <map>
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif
#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#endif
#ifdef USE_COVER
#include "esphome/components/cover/cover.h"
#endif
#ifdef USE_LIGHT
#include "esphome/components/light/light_state.h"
#endif
#ifdef USE_SELECT
#include "esphome/components/select/select.h"
#endif
#ifdef USE_NUMBER
#include "esphome/components/number/number.h"
#endif
#include "esphome/components/sx126x/sx126x.h"
#include "esphome/components/lora_api_wire/crypto.h"
#include "nmea_fix.h"
#include "esphome/components/lora_api_wire/discovery.h"
#include "esphome/components/lora_api_wire/control.h"
#include "esphome/components/lora_api_wire/radio_tx.h"
#include "esphome/components/lora_api_wire/durable_transport.h"
namespace esphome::lora_api_node {
class LoraApiNode : public Component {
 public:
  void set_discovery(bool enabled,const std::string &network){discovery_enabled_=enabled;network_=network;}
  void set_scan_discovery(bool scan){scan_discovery_=scan;}
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void add_lab_channel(uint32_t f){channel_mask_.add_lab(f);}
  void set_scan_presets(uint8_t m){scan_presets_=m;}
  bool profile_allowed(const lora_api_wire::Phy &p)const{return p.valid(channel_mask_)&&(!scan_discovery_||lora_api_wire::scan_phy_allowed(p,channel_mask_,scan_presets_));}
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_policy(int cap,uint32_t duty,int initial,int hardware,int profile){max_power_=cap;budget_.limit_ms=duty;power_=initial;hardware_max_=hardware;profile_=profile;if(profile_!=2)budget_.allow_lab_override(false);}
  void set_lab_override_allowed(bool allowed){budget_.allow_lab_override(allowed&&profile_==2);}
  bool set_airtime_override(bool enabled);
  void set_identity(const std::string &n,const std::string &f){snapshot_.name=n;snapshot_.friendly=f;}
  void set_key_byte(unsigned i,uint8_t v){if(i<key_.size())key_[i]=v;}
  void set_auto_discovery(bool enabled){auto_discovery_=enabled;}
  void set_nmea_fix_guard(bool enabled){nmea_fix_guard_=enabled;}
  void set_event_updates(bool enabled,uint32_t minimum_seconds){event_updates_=enabled;event_min_ms_=minimum_seconds*1000u;}
  void add_event_threshold(const std::string &id,float threshold){event_thresholds_[id]=threshold;}
  void set_gps_min_distance(float meters){gps_min_distance_=meters;}
  void add_event_entity(const std::string &id){event_ids_.push_back(id);}
  void exclude_sensor(sensor::Sensor *s){excluded_.push_back(s);}
  void exclude_entity(const std::string &id){excluded_ids_.push_back(id);}
  void set_delta_updates(bool v){delta_updates_=v;}
  void set_extended_catalog(bool v){snapshot_.extended=v;}
  void export_actuator(const std::string &id){actuator_ids_.push_back(id);}
 #ifdef USE_SENSOR
  void add_sensor(sensor::Sensor *s,const std::string &id,const std::string &name,const std::string &unit,const std::string &cls,unsigned decimals){sources_.push_back([s](lora_api_wire::Field &f){f.value=s->has_state()?s->state:NAN;});snapshot_.fields.push_back({id,name,unit,cls,uint8_t(decimals),NAN});if(snapshot_.extended){auto &f=snapshot_.fields.back();std::array<char,MAX_ICON_LENGTH> icon{};const char *v=s->get_icon_to(icon);f.icon=v?v:"";f.category=uint8_t(s->get_entity_category());f.state_class=uint8_t(s->get_state_class());}}
#endif
  void receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr);
  // ByteView in newer ESPHome is borrowed; copy before entering the common decoder.
  template<class Packet> void receive_packet(const Packet &packet,float rssi,float snr){receive_packet(std::vector<uint8_t>(packet.begin(),packet.end()),rssi,snr);}
  void observe_nmea(const std::vector<uint8_t>& bytes);
  float get_setup_priority() const override{return setup_priority::LATE;}
  void setup() override;void loop() override;void dump_config() override;
 protected:
  bool prepare_catalog();
 size_t catalog_max_parts_=0;
  void read_field(size_t i,lora_api_wire::Field &f,uint32_t now);
  bool changed_event(uint32_t now);
  bool event_updates_=true,delta_updates_=true;
  uint32_t acked_seq_=0;
  uint32_t event_min_ms_=10000,last_snapshot_start_=0,last_event_poll_=0;
  std::vector<std::string> event_ids_;
  std::vector<size_t> event_indices_;
  std::map<std::string,float> event_thresholds_;
  float gps_min_distance_=0;
  size_t gps_lat_=SIZE_MAX,gps_lon_=SIZE_MAX;
  bool auto_discovery_=false,nmea_fix_guard_=true;
  std::vector<sensor::Sensor*> excluded_;std::vector<std::string> excluded_ids_,actuator_ids_;
  std::map<std::string,std::function<bool(float)>> actuators_;
  std::map<std::string,std::function<bool(const lora_api_wire::LightCommand &)>> lights_;
  bool execute_actuator(const lora_api_wire::Control &c);
  enum class TxKind { None, Snapshot, Receipt, CommandReceipt, JoinRequest, JoinConfirm };
  TxKind tx_kind_=TxKind::None;
  void finish_tx();
  lora_api_wire::ChannelPlan channel_mask_=lora_api_wire::ALL_CHANNELS;
  uint8_t scan_presets_=lora_api_wire::ALL_SCAN_PRESETS;
  uint32_t active_channel_=lora_api_wire::BOOTSTRAP_KHZ, pending_channel_=0, channel_deadline_=0, switch_due_=0;
  bool channel_trial_=false, channel_switch_ready_=false, channel_recover_=false;
  uint32_t join_handoff_=0;
  lora_api_wire::Phy active_phy_{},pending_phy_{},handoff_phy_{},last_verified_phy_{};
  bool scan_restore_=false;
  uint8_t scan_preferred_retries_=0;
  bool tune(const lora_api_wire::Phy &p);
  int32_t migration_token_=0; uint32_t migration_lease_=0,trial_rearm_due_=0;
  bool migration_committed_=false,migration_verified_=false;
  bool pump_channel(uint32_t now);
  void receive_restart(const lora_api_wire::Bytes &packet);
  void receive_offer(const lora_api_wire::Bytes &packet);
  void restart_discovery(uint32_t now);
  void pump_discovery(uint32_t now);
  enum class JoinState { Search, WaitOffer, Confirm, Associated };
  JoinState join_state_=JoinState::Search;
  bool discovery_enabled_=false,join_verified_=false,scan_discovery_=false,scan_advance_=false;
  std::string network_="home";
  lora_api_wire::Association association_;
  lora_api_wire::Header request_header_{};
  lora_api_wire::Bytes join_packet_;
  uint32_t join_due_=0,last_budget_log_=0; bool budget_block_logged_=false;
  bool save_settings(int8_t power,uint32_t interval);
  lora_api_wire::SessionGuard response_guard_;
  int max_power_=10;
  uint8_t hardware_max_=22,profile_=0;
  lora_api_wire::Bytes command_receipt_;
  bool command_receipt_pending_=false;
  uint32_t command_receipt_due_=0;
  lora_api_wire::DurableAirtimeBudget budget_;
  lora_api_wire::RadioTx tx_;
  lora_api_wire::Key up_key_{};
  lora_api_wire::Bytes receipt_packet_;
  uint32_t control_seq_=0,interval_=180,ack_deadline_=0,receipt_due_=0;
  int8_t power_=10;
  unsigned retry_=0;
  bool waiting_=false,receipt_pending_=false,force_full_=true;
  sx126x::SX126x *radio_=nullptr;lora_api_wire::Key key_{};lora_api_wire::Snapshot snapshot_;lora_api_wire::Mac mac_{};std::vector<std::function<void(lora_api_wire::Field &)>> sources_;lora_api_wire::Bytes payload_;uint32_t boot_=0,seq_=0,next_snapshot_=0,next_part_=0;size_t part_=0,count_=0;bool sending_=false,fix_valid_=false,rmc_seen_=false;uint32_t last_rmc_=0;
};
}
