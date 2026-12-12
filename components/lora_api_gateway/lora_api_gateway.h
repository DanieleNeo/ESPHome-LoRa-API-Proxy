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
  void set_scan_discovery(bool scan){scan_discovery_=scan;}
  bool radio_associated() const {return association_.valid&&nodes_[0].online&&snapshot_header_.version==lora_api_wire::ASSOCIATED_VERSION;}
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_policy(int cap,uint32_t duty){(void)cap;budget_.limit_ms=duty;}
  bool request_channel(uint32_t khz);
  uint32_t active_channel() const{return active_channel_;}
  uint32_t preferred_channel() const{return preferred_channel_;}
  const std::string &migration_status()const{return migration_status_;}
  bool migrating()const{return requested_channel_!=0;}
  bool can_apply_local_power()const{return !migrating()&&!discovery_window_&&!response_pending_&&!offer_pending_&&!tx_.busy()&&command_packet_.empty();}
  void queue_command(const protocol::Message &m);
  void set_key_byte(unsigned i,uint8_t v){if(i<key_.size())key_[i]=v;}
  void set_radio_key_byte(unsigned i,uint8_t v){if(i<radio_key_.size())radio_key_[i]=v;}
  void set_mdns_discovery(bool enabled){mdns_discovery_=enabled;}
  void set_base_port(uint16_t port){base_port_=port;}
  // Legacy aliases for older YAML configurations.
  bool tracker_online() const{return nodes_[0].online;}
  unsigned registered_nodes() const {unsigned n=0;for(const auto &node:nodes_)if(!node.name.empty())++n;return n;}
  unsigned online_nodes() const {unsigned n=0;for(const auto &node:nodes_)if(node.online)++n;return n;}
  float rssi() const{return rssi_;}float snr() const{return snr_;}
  unsigned client_count() const{return clients_.size();}
  bool mdns_published() const{return mdns_registry_.published();}
  void receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr);
  // ByteView in newer ESPHome is borrowed; copy before entering the common decoder.
  template<class Packet> void receive_packet(const Packet &packet,float rssi,float snr){receive_packet(std::vector<uint8_t>(packet.begin(),packet.end()),rssi,snr);}
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::AFTER_WIFI;}
 protected:
  enum class TxKind { None, Response, Command, JoinOffer };
  TxKind tx_kind_=TxKind::None;
  uint32_t tx_seq_=0, trial_tx_started_=0;
  lora_api_wire::SnapshotWatermark replay_;
  void finish_tx();
  bool pump_channel(uint32_t now);
  void restore_channel_preference();
  bool save_channel_preference(uint32_t khz);
  uint16_t channel_mask_=lora_api_wire::ALL_CHANNELS;
  uint32_t active_channel_=lora_api_wire::BOOTSTRAP_KHZ,requested_channel_=0,channel_deadline_=0,switch_due_=0;
  bool channel_switch_ready_=false,channel_trial_=false,channel_recover_=false;
  std::string migration_status_="Bootstrap active";
  uint32_t preferred_channel_=lora_api_wire::BOOTSTRAP_KHZ, next_window_=0, window_end_=0;
  bool discovery_window_=false, auto_apply_pending_=false, scan_discovery_=false;
  uint32_t previous_channel_=lora_api_wire::BOOTSTRAP_KHZ;
  void receive_join(const lora_api_wire::Bytes &packet,uint32_t now);
  void pump_join(uint32_t now);
  bool discovery_enabled_=true,require_association_=false;
  std::string network_="home";
  lora_api_wire::Association association_,candidate_;
  lora_api_wire::Bytes offer_packet_;
  uint32_t offer_due_=0,offer_created_=0;
  bool offer_pending_=false;
  void close_node(unsigned node);
  void prepare_response(const lora_api_wire::Header &h,uint32_t now);
  void receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now);
  void pump_response(uint32_t now);
  void pump_command(uint32_t now);
  void clear_commands();
  struct PendingCommand {lora_api_wire::Operation op;int32_t value;uint32_t at;};
  std::deque<PendingCommand> commands_;
  lora_api_wire::Header command_header_{};
  lora_api_wire::Bytes command_packet_;
  uint32_t command_due_=0, command_started_=0, receipt_state_seq_=0;
  unsigned command_attempts_=0;
  lora_api_wire::Operation active_command_=lora_api_wire::Operation::None;
  sx126x::SX126x *radio_=nullptr;
  lora_api_wire::Mac gateway_mac_{};
  lora_api_wire::Key down_key_{};
  lora_api_wire::Snapshot descriptor_;
  lora_api_wire::Header snapshot_header_{},response_header_{};
  lora_api_wire::Bytes response_packet_;
  lora_api_wire::DurableAirtimeBudget budget_;
  lora_api_wire::RadioTx tx_;
  lora_api_wire::Operation queued_=lora_api_wire::Operation::None,inflight_=lora_api_wire::Operation::None;
  int32_t queued_value_=0;
  uint32_t gateway_epoch_=0,control_seq_=0,response_due_=0,queued_at_=0;
  unsigned attempts_=0;
  bool control_ready_=false,response_pending_=false,response_confirmed_=false;

  void update_mdns(uint32_t now);
  MdnsRegistry mdns_registry_;
  uint32_t mdns_last_check_=0;
  bool mdns_discovery_=true;
  std::array<protocol::Node,1> nodes_{};
  std::array<int,1> listeners_{{-1}};
  std::array<uint8_t,32> key_{};lora_api_wire::Key radio_key_{};
  lora_api_wire::Assembly assembly_;
  float rssi_=NAN,snr_=NAN;
  noise::NoiseContext context_;
  std::vector<std::unique_ptr<Client>> clients_;
  uint16_t base_port_=6054;
};
}
