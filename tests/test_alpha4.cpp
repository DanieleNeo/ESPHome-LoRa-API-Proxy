#include "../components/lora_api_node/event_updates.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
using namespace esphome::lora_api_node;
int main(){
 Field a,b;a.kind=b.kind=EntityKind::Numeric;a.decimals=b.decimals=2;
 assert(!event_state_changed(a,b));a.value=4.01f;b.value=4.014f;assert(!event_state_changed(a,b));b.value=4.016f;assert(event_state_changed(a,b));b.value=NAN;assert(event_state_changed(a,b));
 a.kind=b.kind=EntityKind::Text;a.text_valid=b.text_valid=false;a.text="x";assert(!event_state_changed(a,b));b.text_valid=true;assert(event_state_changed(a,b));a.text_valid=true;assert(event_state_changed(a,b));
 a.kind=b.kind=EntityKind::Button;assert(!event_state_changed(a,b));assert(!event_default(a.kind));assert(event_default(EntityKind::Switch));assert(event_default(EntityKind::Binary));assert(event_default(EntityKind::Number));assert(!event_default(EntityKind::Numeric));assert(!event_default(EntityKind::Text));
 assert(event_due(10000,0,9750,10000));assert(!event_due(9999,0,9500,10000));assert(!event_due(10000,0,9800,10000));assert(event_due(5000,UINT32_MAX-5000,UINT32_MAX-100,10000));
 std::cout<<"PASS: event comparator, unavailable states, defaults and wrap-safe scheduler\\n";
}
