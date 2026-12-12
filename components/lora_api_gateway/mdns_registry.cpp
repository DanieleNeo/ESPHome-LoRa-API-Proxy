#include "lora_api_gateway.h"
#include "esphome/core/defines.h"
#include "esphome/core/log.h"
#ifdef USE_MDNS
#include "esphome/core/application.h"
#include "esphome/components/wifi/wifi_component.h"
#include <esp_netif.h>
#include <mdns.h>
#include <esp_err.h>
#endif

namespace esphome::lora_api_gateway {
static const char *const MDNS_TAG = "lora_api_gateway.mdns";
#ifdef USE_MDNS
namespace {
class EspMdnsBackend {
 public:
  bool service_exists(const MdnsRecord &r) const {
    return mdns_service_exists("_esphomelib", "_tcp", r.name.c_str());
  }
  bool remove(const MdnsRecord &r) const {
    if (!mdns_hostname_exists(r.name.c_str())) return true;
    const auto err = mdns_delegate_hostname_remove(r.name.c_str());
    if (err != ESP_OK) {
      ESP_LOGW(MDNS_TAG, "Remove %s failed: %s", r.name.c_str(), esp_err_to_name(err));
      return false;
    }
    ESP_LOGI(MDNS_TAG, "Withdrawn %s.local", r.name.c_str());
    return true;
  }
  // Use the physical ESPHome mDNS responder and a delegated hostname, never a second responder.
  bool add(const MdnsRecord &r) const {
    if (r.name == App.get_name().c_str() || mdns_hostname_exists(r.name.c_str())) {
      ESP_LOGW(MDNS_TAG, "Hostname %s already exists; no virtual announcement", r.name.c_str());
      return false;
    }
    mdns_ip_addr_t ip{};
    ip.addr.type = ESP_IPADDR_TYPE_V4;
    ip.addr.u_addr.ip4.addr = r.ipv4;
    auto err = mdns_delegate_hostname_add(r.name.c_str(), &ip);
    if (err != ESP_OK) {
      ESP_LOGW(MDNS_TAG, "Delegate %s failed: %s", r.name.c_str(), esp_err_to_name(err));
      return false;
    }
    mdns_txt_item_t txt[] = {
      {"mac", r.mac.c_str()}, {"friendly_name", r.friendly.c_str()},
      {"version", "2026.11.0"}, {"platform", "ESP32"},
      {"board", "loraproxy.virtual_node"},
      {"api_encryption", "Noise_NNpsk0_25519_ChaChaPoly_SHA256"},
      {"project_name", "loraproxy.virtual_node"}, {"project_version", "0.5.2-alpha1-fix1"}
    };
    err = mdns_service_add_for_host(r.name.c_str(), "_esphomelib", "_tcp",
                                    r.name.c_str(), r.port, txt, sizeof(txt)/sizeof(txt[0]));
    if (err != ESP_OK) {
      ESP_LOGW(MDNS_TAG, "Service %s failed: %s", r.name.c_str(), esp_err_to_name(err));
      const auto cleanup = mdns_delegate_hostname_remove(r.name.c_str());
      if (cleanup != ESP_OK)
        ESP_LOGW(MDNS_TAG, "Delegate cleanup failed: %s; manual API remains available", esp_err_to_name(cleanup));
      return false;
    }
    ESP_LOGI(MDNS_TAG, "Announced %s.local:%u MAC=%s", r.name.c_str(), unsigned(r.port), r.mac.c_str());
    return true;
  }
};
uint32_t station_ipv4() {
  if (wifi::global_wifi_component == nullptr || !wifi::global_wifi_component->is_connected()) return 0;
  auto *netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
  esp_netif_ip_info_t info{};
  if (netif == nullptr || esp_netif_get_ip_info(netif, &info) != ESP_OK) return 0;
  return info.ip.addr;
}
} // namespace
#endif
void LoraApiGateway::update_mdns(uint32_t now) {
  if (!mdns_discovery_ || uint32_t(now - mdns_last_check_) < 5000u) return;
  mdns_last_check_ = now;
#ifdef USE_MDNS
  EspMdnsBackend backend;
  for(unsigned i=0;i<MAX_NODES;++i){
  MdnsRecord desired;
  const auto &n = nodes_[i];
  if (n.online && listeners_[i] >= 0) {
    desired = {n.name, n.compact_mac, n.friendly, n.port, station_ipv4()};
  }
  mdns_registries_[i].sync(desired, backend);
  }
#else
  ESP_LOGW(MDNS_TAG, "Native mDNS disabled; virtual API is still available manually");
  mdns_discovery_ = false;
#endif
}
}
