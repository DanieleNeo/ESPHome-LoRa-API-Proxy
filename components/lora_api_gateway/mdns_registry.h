#pragma once
#include <cstdint>
#include <string>

namespace esphome::lora_api_gateway {
// No ESP-IDF dependency: lifecycle can be tested using a fake backend.
struct MdnsRecord {
  std::string name, mac, friendly;
  uint16_t port = 0;
  uint32_t ipv4 = 0;  // network byte order
  bool operator==(const MdnsRecord &o) const {
    return name == o.name && mac == o.mac && friendly == o.friendly &&
           port == o.port && ipv4 == o.ipv4;
  }
};
inline bool valid_mdns_record(const MdnsRecord &r) {
  if (r.name.empty() || r.name.size() > 63 || r.name.front() == '-' ||
      r.name.back() == '-' || r.mac.size() != 12 || !r.port || !r.ipv4) return false;
  for (char c : r.name)
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  for (char c : r.mac)
    if (!((c >= 'a' && c <= 'f') || (c >= '0' && c <= '9'))) return false;
  return true;
}
// Backend owns only delegated hosts created by this registry. Retire a stale
// record before publishing another; never remove a foreign or physical host.
class MdnsRegistry {
 public:
  template<class Backend> void sync(const MdnsRecord &desired, Backend &backend) {
    const bool wanted = valid_mdns_record(desired);
    if (owned_ && (!wanted || !(desired == current_) || !backend.service_exists(current_))) {
      if (!backend.remove(current_)) return;
      owned_ = false;
      current_ = {};
    }
    if (!owned_ && wanted && backend.add(desired)) {
      current_ = desired;
      owned_ = true;
    }
  }
  bool published() const { return owned_; }
 private:
  MdnsRecord current_{};
  bool owned_ = false;
};
}
