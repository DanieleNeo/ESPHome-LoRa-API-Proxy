#pragma once
#include "esphome/core/component.h"
#include "esphome/components/noise/noise_handshake.h"
#include "esphome/components/lora_api_wire/crypto.h"
#include "proxy_protocol.h"
#include "esphome/components/lora_api_wire/control.h"
#include "esphome/components/lora_api_wire/radio_tx.h"
#include "esphome/components/lora_api_wire/durable_transport.h"
#include "esphome/components/sx126x/sx126x.h"
#include "mdns_registry.h"
#include "esphome/components/lora_api_wire/discovery.h"
#include <array>
#include <deque>
#include <memory>
#include <vector>
namespace esphome::lora_api_gateway {
class Client;
class LoraApiGateway : public Component {
 public:
  LoraApiGateway();
  ~LoraApiGateway();
  void set_discovery(bool enabled,bool required,const std::string &network){discovery_enabled_=enabled;require_association_=required;network_=network;}
  void set_restart_announcements(bool enabled){restart_announcements_=enabled;}
  void set_scan_discovery(bool scan){scan_discovery_=scan;}
  bool radio_associated() const {for(unsigned i=0;i<MAX_NODES;++i)if(radio_associated(i))return true;return false;}
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void add_lab_channel(uint32_t f){channel_mask_.add_lab(f);}
  void set_scan_presets(uint8_t m){scan_presets_=m;}
  bool profile_allowed(const lora_api_wire::Phy &p)const{return p.valid(channel_mask_)&&(!scan_discovery_||lora_api_wire::scan_phy_allowed(p,channel_mask_,scan_presets_));}
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_policy(int cap,uint32_t duty,unsigned profile=0){(void)cap;budget_.limit_ms=duty;regulatory_profile_=profile;if(profile!=2)budget_.allow_lab_override(false);}
  void set_lab_override_allowed(bool allowed){budget_.allow_lab_override(allowed&&regulatory_profile_==2);}
  bool set_airtime_override(bool enabled);
  bool request_channel(uint32_t khz);
  bool request_profile(const lora_api_wire::Phy &p);
  lora_api_wire::Phy active_phy()const{return active_phy_;}
  std::string airtime_status(uint32_t now);
  bool scan_mode()const{return scan_discovery_;}
  bool forget_node(unsigned slot);
  std::string member_identity(unsigned slot)const;
  std::string membership_summary()const;
  uint32_t active_channel() const{return active_channel_;}
  uint32_t preferred_channel() const{return preferred_channel_;}
  const std::string &migration_status()const{return migration_status_;}
  bool migrating()const{return requested_channel_!=0;}
  bool survey_acquire();
  bool survey_restore();
  bool survey_should_yield() const;
  void survey_finish(){survey_owned_=false;}
  bool survey_owned()const{return survey_owned_;}
  sx126x::SX126x *survey_radio()const{return radio_;}
  bool can_apply_local_power()const{return !survey_owned_&&!migrating()&&!discovery_window_&&radio_idle();}
  void queue_command(const protocol::Message &m,unsigned slot=0);
  void set_key_byte(unsigned i,uint8_t v){if(i<key_.size())key_[i]=v;}
  void set_radio_key_byte(unsigned i,uint8_t v){if(i<radio_key_.size())radio_key_[i]=v;}
  void set_mdns_discovery(bool enabled){mdns_discovery_=enabled;}
  void set_base_port(uint16_t port){base_port_=port;}
  // Legacy aliases for older YAML configurations.
  bool tracker_online() const{return nodes_[0].online;}
  unsigned registered_nodes() const {unsigned n=0;for(const auto &p:peers_)if(p.replay.bound())++n;return n;}
  unsigned online_nodes() const {unsigned n=0;for(const auto &node:nodes_)if(node.online)++n;return n;}
  float rssi() const{return peers_[0].rssi;}float snr() const{return peers_[0].snr;}
  unsigned client_count() const{return clients_.size();}
  bool mdns_published() const{for(const auto &r:mdns_registries_)if(r.published())return true;return false;}
  void receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr);
  // ByteView in newer ESPHome is borrowed; copy before entering the common decoder.
  template<class Packet> void receive_packet(const Packet &packet,float rssi,float snr){receive_packet(std::vector<uint8_t>(packet.begin(),packet.end()),rssi,snr);}
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::AFTER_WIFI;}
 protected:
  bool survey_owned_=false;
  enum class TxKind { None, Response, Command, JoinOffer, Restart };
  TxKind tx_kind_=TxKind::None;
  bool rx_guard_active_=false;
  uint32_t rx_guard_until_=0,tx_started_=0,tx_seq_=0, trial_tx_started_=0;
  void finish_tx();
  bool pump_channel(uint32_t now);
  enum class MigrationPhase {Idle,Prepare,Commit,Verify,Finalize,Recover};
  MigrationPhase group_phase_=MigrationPhase::Idle;
  uint16_t group_members_=0,group_done_=0;
  int32_t group_token_=0;uint32_t group_id_=0,group_retune_due_=0;
  int group_wait_slot_=-1;bool group_failed_=false,group_durable_=false;
  bool pump_group(uint32_t now);
  void group_receipt(lora_api_wire::Operation op,bool accepted);
  void group_phase(MigrationPhase phase,uint32_t now);
  void group_end(bool success);
  void restore_channel_preference();
  bool save_channel_preference(uint32_t khz);
  bool tune(const lora_api_wire::Phy &p);
  lora_api_wire::Phy active_phy_{}, previous_phy_{}, requested_phy_{}, preferred_phy_{};
  bool profile_transaction_=false;
  lora_api_wire::ChannelPlan channel_mask_=lora_api_wire::ALL_CHANNELS;
  uint8_t scan_presets_=lora_api_wire::ALL_SCAN_PRESETS;
  uint32_t active_channel_=lora_api_wire::BOOTSTRAP_KHZ,requested_channel_=0,channel_deadline_=0;
  bool channel_trial_=false;
  std::string migration_status_="Bootstrap active";
  uint32_t preferred_channel_=lora_api_wire::BOOTSTRAP_KHZ, next_window_=0, window_end_=0;
  bool discovery_window_=false, scan_discovery_=false;
  uint32_t previous_channel_=lora_api_wire::BOOTSTRAP_KHZ;
  void receive_join(const lora_api_wire::Bytes &packet,uint32_t now);
  void pump_join(uint32_t now);
  void arm_restart_announcements();
  void pump_restart_announcement(uint32_t now);
  bool restart_announcements_=true;
  lora_api_wire::Bytes restart_packet_;
  unsigned restart_remaining_=0;
  uint32_t restart_started_=0,restart_due_=0;
  bool discovery_enabled_=true,require_association_=false;
  std::string network_="home";
  void close_node(unsigned node);
  void prepare_response(const lora_api_wire::Header &h,uint32_t now);
  void receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now);
  void pump_response(uint32_t now);
  void pump_command(uint32_t now);
  void clear_commands();
  struct PendingCommand {lora_api_wire::Operation op;int32_t value;uint32_t at;uint32_t schema=0;float argument=0;lora_api_wire::LightCommand light{};};
  // Stable slots are persisted by the replay store, including offline membership.
  static constexpr unsigned MAX_NODES=8;
  struct Peer {
    lora_api_wire::SnapshotWatermark replay;
    lora_api_wire::Association association,candidate;
    lora_api_wire::Bytes offer_packet;
    uint32_t offer_due=0,offer_created=0;
    bool offer_pending=false;
    std::deque<PendingCommand> commands;
    lora_api_wire::Header command_header{},snapshot_header{},response_header{};
    lora_api_wire::Bytes command_packet,response_packet;
    uint32_t command_due=0,command_started=0,receipt_state_seq=0;
    unsigned command_attempts=0;
    lora_api_wire::Operation active_command=lora_api_wire::Operation::None;
    lora_api_wire::Snapshot descriptor;
    lora_api_wire::Operation queued=lora_api_wire::Operation::None,inflight=lora_api_wire::Operation::None;
    int32_t queued_value=0;
    uint32_t response_due=0,queued_at=0;
    unsigned attempts=0;
    bool response_pending=false,response_confirmed=false;
    lora_api_wire::Assembly assembly;
    float rssi=NAN,snr=NAN;
  };
  std::array<Peer,MAX_NODES> peers_{};
  unsigned selected_=0,tx_peer_=0,next_peer_=0;
  Peer &peer(){return peers_[selected_];}
  const Peer &peer()const{return peers_[selected_];}
  int find_peer(const lora_api_wire::Mac &mac) const;
  int free_peer(uint32_t now) const;
  unsigned sole_slot()const;
  bool restore_peers();
  virtual bool ensure_listener(unsigned slot);
  bool radio_idle()const;
  bool can_schedule_command()const;
  bool radio_associated(unsigned slot)const;
  sx126x::SX126x *radio_=nullptr;
  lora_api_wire::Mac gateway_mac_{};
  lora_api_wire::Key down_key_{};
  lora_api_wire::DurableAirtimeBudget budget_;
  lora_api_wire::RadioTx tx_;
  uint32_t gateway_epoch_=0,control_seq_=0;
  bool control_ready_=false;unsigned regulatory_profile_=0;

  void update_mdns(uint32_t now);
  std::array<MdnsRegistry,MAX_NODES> mdns_registries_{};
  uint32_t mdns_last_check_=0;
  bool mdns_discovery_=true;
  std::array<protocol::Node,MAX_NODES> nodes_{};
  std::array<int,MAX_NODES> listeners_;
  std::array<uint8_t,32> key_{};lora_api_wire::Key radio_key_{};
  noise::NoiseContext context_;
  std::vector<std::unique_ptr<Client>> clients_;
  uint16_t base_port_=6054;
};
}
