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
#ifdef USE_FAN
#include "esphome/components/fan/fan.h"
#endif
#ifdef USE_LOCK
#include "esphome/components/lock/lock.h"
#endif
#ifdef USE_VALVE
#include "esphome/components/valve/valve.h"
#endif
#ifdef USE_CLIMATE
#include "esphome/components/climate/climate.h"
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
#include "entity_adapter.h"
#include "../lora_api_wire/power_trial.h"
#include "esphome/components/lora_api_wire/discovery.h"
#include "esphome/components/lora_api_wire/control.h"
#include "esphome/components/lora_api_wire/radio_tx.h"
#include "esphome/components/lora_api_wire/runtime_airtime.h"
#include "esphome/components/lora_api_wire/ota_credentials.h"
#include "esphome/components/lora_api_wire/ota_boot_health.h"
#include "esphome/components/lora_api_wire/ota_installed.h"
#include "esphome/components/lora_api_wire/ota_activation.h"
#include "esphome/components/lora_api_wire/ota_staging_runtime.h"
#include "esphome/core/hal.h"
#ifdef USE_LAP_OTA_NODE
#include "esphome/components/lora_api_wire/ota_device_esp32.h"
#include "esphome/components/lora_api_wire/ota_manifest_mbedtls.h"
#endif
namespace esphome::lora_api_node {
class LoraApiNode : public Component {
 public:
#ifdef USE_LAP_OTA_NODE
  void configure_ota_deployment(const std::string &board,uint64_t minimum,std::function<bool()> health){ota_board_=board;ota_minimum_=minimum;ota_health_=std::move(health);}
  void set_ota_signing_key_byte(unsigned i,uint8_t v){if(i<ota_signing_key_.size())ota_signing_key_[i]=v;}
  // Trusted local C++ calls only. No HA or RF action grants a receive lease.
  bool provision_local_ota(); // explicit commissioning; reboot separately
  bool authorize_local_ota(uint32_t duration,lora_api_wire::ota::AirtimeMode mode,bool activate);
  bool authorize_local_ota_recovery();
  void stop_local_ota();
#endif
  void set_discovery(bool enabled,const std::string &network){discovery_enabled_=enabled;network_=network;}
  void set_scan_discovery(bool scan){scan_discovery_=scan;}
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void add_lab_channel(uint32_t f){channel_mask_.add_lab(f);}
  void set_scan_presets(uint8_t m){scan_presets_=m;}
  bool profile_allowed(const lora_api_wire::Phy &p)const{return p.valid(channel_mask_)&&(!scan_discovery_||lora_api_wire::scan_phy_allowed(p,channel_mask_,scan_presets_));}
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_power_trial_enabled(bool enabled){power_trial_enabled_=enabled;}
  void set_policy(int cap,uint32_t duty,int initial,int hardware,int profile){max_power_=cap;budget_.limit_ms=duty;power_=initial;hardware_max_=hardware;profile_=profile;budget_.set_eu(profile==0);if(profile_!=2)budget_.allow_lab_override(false);if(profile_!=0)budget_.set_fast_limit(0);}
  // Trusted local boot supervisor only; never exposed through radio or Native API.
  bool begin_boot_health(const lora_api_wire::ota::Manifest &candidate,uint64_t challenge);
  lora_api_wire::ota::BootProof poll_boot_health();
  uint64_t boot_health_association();
  bool boot_activation_ready();
  // Trusted owner binds the exact staged signed manifest and rechecks policy
  // inside the action. Explicit arm required; no public ESPHome action yet.
  bool arm_remote_activation(const lora_api_wire::ota::BootHealthIdentity &identity,std::function<void()> action);
  void end_remote_activation(){if(activation_.active()){if(packed_cleanup_){activation_.reset();activation_action_={};}else disarm_ota_rx();}}
  // Owner supplies identity only from the verified stable boot journal.
  bool arm_installed_report(const lora_api_wire::ota::BootHealthIdentity &identity);
  void end_installed_report(){if(installed_report_)disarm_ota_rx();}
  // Optional trusted local lifecycle owner; one callback, installed before loop.
  bool set_local_boot_tick(std::function<void(uint32_t)> tick){if(local_boot_tick_||!tick)return false;local_boot_tick_=std::move(tick);return true;}
  void end_boot_health(){if(boot_health_.active())disarm_ota_rx();}
  // Local owner supplies the exclusive staging adapter and trusted release floor.
  // Its referenced storage, base, decoder and crypto must outlive the session.
  using VerifiedStage=std::function<bool(const lora_api_wire::ota::SignedManifest &,lora_api_wire::ota::BootHealthIdentity &)>;
  bool packed_ota_active()const{return bool(packed_cleanup_);}
  bool installed_report_active()const{return installed_report_;}
  bool remote_activation_active()const{return activation_.active();}
  template<class Stage> bool begin_packed_ota(std::shared_ptr<Stage> stage,const lora_api_wire::ota::Policy &policy,lora_api_wire::ota::AirtimeMode mode,VerifiedStage verified={},std::function<void()> activate={}){
    using namespace lora_api_wire::ota;
    if(!stage||packed_cleanup_||(activate&&!verified)||policy.target!=mac_||(mode==AirtimeMode::Fast&&!budget_.fast_allowed(channel_mask_)))return false;
    auto session=arm_ota_rx([this,stage,mode,verified,activate](auto &secure,const auto &m){
      if(m.op==OtaOp::Activate){if(activate)activation_.accept(m,millis());return;}
      lora_api_wire::Bytes frame;auto result=stage->receive_authenticated(secure,m,frame);
      if(result==StageRx::Fault){disarm_ota_rx();return;}
      if(result==StageRx::Response){
        SignedManifest manifest{};
        if(verified&&!packed_verified_&&stage->verified_manifest(manifest)){
          BootHealthIdentity identity{};
          if(!verified(manifest,identity)||(activate&&!activation_.arm(identity,millis()))){disarm_ota_rx();return;}
          packed_verified_=true;if(activate)activation_action_=activate;
        }
        stage_ota_tx(frame,mode,millis());
      }
    });
    if(!session)return false;
    if(!stage->arm(*session,policy)){disarm_ota_rx();return false;}
    packed_verified_=false;packed_session_=std::move(session);packed_cleanup_=[stage](){stage->disarm();};return true;
  }
  void end_packed_ota(){if(packed_cleanup_)disarm_ota_rx();}
  void set_ota_key_byte(unsigned index,uint8_t value){ota_credential_.set_key_byte(index,value);}
  bool set_fast_airtime_limit(uint32_t cap){return budget_.set_fast_limit(profile_==0?cap:0)&&(!cap||profile_==0);}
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
  void set_passive_survey(int busy,int dio){passive_busy_=busy;passive_dio_=dio;}
  void set_traffic_spacing(bool v){traffic_spacing_=v;}
  void set_adaptive_compression(bool v){adaptive_compression_=v;}
  void set_delta_updates(bool v){delta_updates_=v;}
  void set_extended_catalog(bool v){snapshot_.extended=v;}
  void export_actuator(const std::string &id){actuator_ids_.push_back(id);}
 #ifdef USE_SENSOR
  void add_sensor(sensor::Sensor *s,const std::string &id,const std::string &name,const std::string &unit,const std::string &cls,unsigned decimals){adapters_.emplace_back([s](lora_api_wire::Field &f){f.value=s->has_state()?s->state:NAN;});snapshot_.fields.push_back({id,name,unit,cls,uint8_t(decimals),NAN});if(snapshot_.extended){auto &f=snapshot_.fields.back();std::array<char,MAX_ICON_LENGTH> icon{};const char *v=s->get_icon_to(icon);f.icon=v?v:"";f.category=uint8_t(s->get_entity_category());f.state_class=uint8_t(s->get_state_class());}}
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
  bool event_updates_=true,delta_updates_=true,adaptive_compression_=true,traffic_spacing_=true;
  uint32_t acked_seq_=0;
  uint32_t event_min_ms_=10000,last_snapshot_start_=0,last_event_poll_=0;
  std::vector<std::string> event_ids_;
  std::vector<size_t> event_indices_;
  std::map<std::string,float> event_thresholds_;
  float gps_min_distance_=0;
  size_t gps_lat_=SIZE_MAX,gps_lon_=SIZE_MAX;
  bool auto_discovery_=false,nmea_fix_guard_=true;
  std::vector<sensor::Sensor*> excluded_;std::vector<std::string> excluded_ids_,actuator_ids_;
  bool execute_actuator(const lora_api_wire::Control &c);
  enum class TxKind { None, Snapshot, Receipt, CommandReceipt, JoinRequest, JoinConfirm, Ota };
  TxKind tx_kind_=TxKind::None;
  void finish_tx();
  bool stage_ota_tx(const lora_api_wire::Bytes &packet,lora_api_wire::ota::AirtimeMode mode,uint32_t now);
  lora_api_wire::ota::LocalOtaRxRoute::SessionHandle arm_ota_rx(lora_api_wire::ota::LocalOtaRxRoute::Handler handler);
  void disarm_ota_rx(){packed_verified_=false;activation_.reset();activation_action_={};installed_report_=false;ota_rx_.disarm();ota_tx_.invalidate();boot_health_.reset();if(packed_cleanup_){auto cleanup=std::move(packed_cleanup_);packed_cleanup_={};cleanup();}packed_session_.reset();}
  bool validate_ota_rx();
  bool packed_verified_=false;
  lora_api_wire::ota::LocalOtaRxRoute ota_rx_;
  lora_api_wire::ota::BootHealthClient boot_health_;
  lora_api_wire::ota::ActivationPermit activation_;std::function<void()> activation_action_;
  bool activation_idle();
  bool installed_report_=false;uint32_t installed_report_at_=0;
  std::function<void(uint32_t)> local_boot_tick_;
#ifdef USE_LAP_OTA_NODE
  void setup_ota_deployment();
  std::string ota_board_;uint64_t ota_minimum_=0;lora_api_wire::ota::PublicKey ota_signing_key_{};
  std::function<bool()> ota_health_;
  lora_api_wire::ota::MbedTlsCrypto ota_crypto_;
  std::unique_ptr<lora_api_wire::ota::Esp32DeviceOtaOwner<LoraApiNode,lora_api_wire::ota::MbedTlsCrypto>> ota_owner_;
#endif
  lora_api_wire::ota::LocalOtaRxRoute::SessionHandle packed_session_;std::function<void()> packed_cleanup_;
  void pump_ota_tx(uint32_t now);
  int passive_busy_=-1,passive_dio_=-1; bool passive_pending_=false;
  lora_api_wire::Receipt passive_receipt_{}; lora_api_wire::Header passive_header_{};
  bool passive_capable()const{return !LAP_NATIVE_ASYNC&&passive_busy_>=0&&passive_dio_>=0&&discovery_enabled_;}
  void run_passive_survey();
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
  lora_api_wire::ota::RuntimeAirtime budget_;
  lora_api_wire::ota::OtaNodeCredential ota_credential_;
  lora_api_wire::ota::OtaTxSlot ota_tx_;
  lora_api_wire::RadioTx tx_;
  lora_api_wire::Key up_key_{};
  lora_api_wire::Bytes receipt_packet_;
  uint32_t control_seq_=0,interval_=180,ack_deadline_=0,receipt_due_=0;
  int8_t power_=10;
  bool power_trial_enabled_=false;
  lora_api_wire::PowerTrial power_trial_;
  unsigned retry_=0;
  bool waiting_=false,receipt_pending_=false,force_full_=true;
  sx126x::SX126x *radio_=nullptr;lora_api_wire::Key key_{};lora_api_wire::Snapshot snapshot_;lora_api_wire::Mac mac_{};std::vector<EntityAdapter> adapters_;lora_api_wire::Bytes payload_;uint32_t boot_=0,seq_=0,next_snapshot_=0,next_part_=0;size_t part_=0,count_=0;bool sending_=false,fix_valid_=false,rmc_seen_=false;uint32_t last_rmc_=0;
};
}
