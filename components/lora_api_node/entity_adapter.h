#pragma once
#include <functional>
#include "esphome/components/lora_api_wire/control.h"
namespace esphome::lora_api_node {
// Type-erased adapter: application-specific read/apply functions travel together
// with their frozen catalog entry. The common node engine never needs a native
// ESPHome entity pointer or a kind-specific command map.
struct EntityAdapter {
 using Reader=std::function<void(lora_api_wire::Field &)>;
 using Command=std::function<bool(const lora_api_wire::Control &)>;
 Reader read;
 Command apply;
 explicit EntityAdapter(Reader r,Command c={}):read(std::move(r)),apply(std::move(c)){}
};
struct DiscoveredEntity {
 lora_api_wire::Field field;
 EntityAdapter adapter;
 DiscoveredEntity(lora_api_wire::Field f,EntityAdapter::Reader r,EntityAdapter::Command c={}):field(std::move(f)),adapter(std::move(r),std::move(c)){}
};
}
