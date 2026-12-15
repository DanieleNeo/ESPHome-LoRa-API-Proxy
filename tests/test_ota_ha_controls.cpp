// Exercise the exact UI adapter against a fake gateway; supervisor/real gateway
// have separate tests. Never claims to run an ESP32 or native HA transport.
#define USE_LAP_OTA_GATEWAY
#include "../components/lora_ota_controls/lora_ota_controls.h"
#include <cassert>
#include <iostream>
using namespace esphome;
namespace esphome {uint32_t millis(){return 1000;}}
using namespace esphome::lora_api_wire::ota;
struct Fake {
 enum class OtaAction:uint8_t {OpenUpload,CloseUpload,PrepareNormal,PrepareFast,EnterFast,Start,Pause,ReturnFast,Cancel,Activate,Reconcile,PrepareDeltaNormal,PrepareDeltaFast};
 std::function<bool()> consent;unsigned calls=0;uint32_t upload=0,fast=0;OtaAction last{};Target target{};bool busy=false;
 bool set_ota_control_consent(std::function<bool()> c){if(consent)return false;consent=std::move(c);return true;}
 bool ota_control_select(const std::string &,const Target &t,const PublicKey &,uint64_t,uint32_t){if(!consent()||busy)return false;target=t;return true;}
 bool ota_control_action(OtaAction a,uint32_t u,uint32_t f){++calls;last=a;upload=u;fast=f;return a==OtaAction::Pause||consent();}
 std::array<std::string,5> ota_control_status()const{return {"Staged - not installed","Idle","selected","8 / 8 B verified","Closed"};}
};
struct Selector:select::Select {void control(size_t)override{}};
int main(){Fake g;bool allow=false;lora_ota_controls::BasicOtaControls<Fake> c;Selector select;select.options={"A","B"};text_sensor::TextSensor result,state;
 c.configure(&g,[&]{return allow;},600000,3600000);c.add_target("board",1,4096);c.add_target("board",1,4096);c.set_mac_byte(0,0,2);c.set_mac_byte(1,0,4);c.set_selector(&select);c.set_result(&result);c.set_status(0,&state);c.setup();assert(g.calls==0&&select.published==0&&state.state=="Staged - not installed");
 c.choose(1);assert(select.published==0);allow=true;g.busy=true;c.choose(1);assert(select.published==0);g.busy=false;c.choose(1);assert(select.published==1&&g.target[0]==4);c.choose(99);assert(select.published==1);
 for(unsigned i=0;i<13;++i){c.press(i);assert(unsigned(g.last)==i&&g.upload==600000&&g.fast==3600000&&result.state.find("accepted")!=std::string::npos);}
 unsigned n=g.calls;c.press(99);assert(g.calls==n);allow=false;c.press(0);assert(result.state.find("refused")!=std::string::npos);c.press(6);assert(result.state.find("accepted")!=std::string::npos);
 std::cout<<"PASS: native adapter startup has no command; selection updates only on success; bounds, explicit action mapping, consent rejection and honest staged status\n";
}
