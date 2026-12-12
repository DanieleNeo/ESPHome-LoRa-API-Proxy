#include "../components/lora_radio/profile.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_radio_ctrl;
namespace p=esphome::lora_api_gateway::protocol;
class FakeRadio : public RadioBackend {public: int calls=0,power=10;bool ok=true;bool configure_power(int8_t v)override{++calls;if(!ok)return false;power=v;return true;}};
int main(){
  Profile base;assert(base.valid(10));auto request=base;request.frequency_khz=868100;request.bandwidth_khz=250;assert(!request.valid(10));request.bandwidth_khz=125;assert(request.valid(10));
  request.sf=12;request.cr=8;request.preamble=32;request.power=-3;
  Profile restored;assert(decode(encode(request),10,restored));assert(restored.same_link(request)&&restored.power==-3);
  auto bad=encode(request);bad[0]=9;assert(!decode(bad,10,restored));bad=encode(request);bad[8]=255;assert(!decode(bad,10,restored));
  FakeRadio r;auto active=base;assert(apply_local(r,request,active,10));assert(r.calls==1&&r.power==-3&&active.same_link(base));assert(apply_local(r,request,active,10)&&r.calls==1);
  request.power=11;assert(!apply_local(r,request,active,10)&&r.calls==1);request.power=4;r.ok=false;assert(!apply_local(r,request,active,10)&&active.power==-3);assert(!base.valid(9));
  request=base;request.bandwidth_khz=250;assert(request.valid(10));assert(decode(encode(request),10,restored)&&restored.bandwidth_khz==250);
  p::Entity original;original.id="proxy_link_rssi";original.key=p::entity_key(original.id);std::vector<p::Entity> v{original};std::set<uint32_t> keys{original.key};p::append_link_diagnostics(v,keys);
  assert(v.size()==3&&keys.size()==3&&v[1].id!=original.id&&v[1].diagnostic&&v[2].diagnostic);
  auto m=p::sensor_info(v[1]);assert(m.type==16&&m.data[m.data.size()-2]==104&&m.data.back()==2);
  p::Node n;n.timeout_ms=420000;n.sensors=v;n.receive(1,-92,100);n.receive(2,10.8f,100);assert(n.online&&n.sensors[1].valid());n.expire(420100);assert(!n.online&&!n.sensors[1].valid());
  std::cout<<"PASS: profile bounds, encoding, local-only apply, failed backend, diagnostic IDs and availability\n";
}
