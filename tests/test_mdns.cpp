#include "../components/lora_api_gateway/mdns_registry.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_gateway;
struct Fake {
  int adds=0, removes=0;
  bool can_add=true, can_remove=true, active=false;
  MdnsRecord last{};
  bool add(const MdnsRecord &r) { ++adds; if(!can_add) return false; active=true;last=r;return true; }
  bool remove(const MdnsRecord &r) { ++removes; assert(r==last);if(!can_remove)return false;active=false;return true; }
  bool service_exists(const MdnsRecord &r) const {return active && r==last;}
};
int main() {
  MdnsRegistry reg; Fake backend;
  MdnsRecord node{"loratracker866","aabbccddeeff","LoRa Tracker",6054,123};
  reg.sync({},backend);assert(backend.adds==0);
  auto invalid=node;invalid.name="-bad";reg.sync(invalid,backend);assert(backend.adds==0);
  invalid=node;invalid.mac="not-a-mac";reg.sync(invalid,backend);assert(backend.adds==0);
  invalid=node;invalid.ipv4=0;reg.sync(invalid,backend);assert(backend.adds==0);
  backend.can_add=false;reg.sync(node,backend);assert(!reg.published()&&backend.adds==1);
  backend.can_add=true;reg.sync(node,backend);assert(reg.published()&&backend.adds==2);
  reg.sync(node,backend);assert(backend.adds==2&&backend.removes==0);
  node.ipv4=456;backend.can_remove=false;reg.sync(node,backend);assert(backend.adds==2&&backend.removes==1);
  backend.can_remove=true;reg.sync(node,backend);assert(backend.adds==3&&backend.removes==2&&backend.last.ipv4==456);
  node.friendly="New name";reg.sync(node,backend);assert(backend.adds==4&&backend.removes==3);
  backend.active=false;reg.sync(node,backend);assert(backend.adds==5&&backend.removes==4);
  reg.sync({},backend);assert(!reg.published()&&backend.removes==5);
  reg.sync({},backend);assert(backend.removes==5);
  reg.sync(node,backend);assert(reg.published()&&backend.adds==6);
  std::cout << "PASS: mDNS record validation, publish, no duplicate, add/remove failure retry, DHCP/name change, service loss, offline/recovery (fake backend)\n";
}
