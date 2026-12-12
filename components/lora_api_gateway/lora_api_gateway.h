#pragma once
#include "esphome/core/component.h"
#include "esphome/components/noise/noise_handshake.h"
#include "esphome/components/lora_api_wire/crypto.h"
#include "proxy_protocol.h"
#include "mdns_registry.h"
#include <array>
#include <memory>
#include <vector>
namespace esphome::lora_api_gateway {
class Client;
class LoraApiGateway : public Component {
 public:
  LoraApiGateway();
  ~LoraApiGateway();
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
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::AFTER_WIFI;}
 protected:
  void close_node(unsigned node);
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
