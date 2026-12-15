#pragma once
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/components/lora_api_gateway/lora_api_gateway.h"
#include "esphome/components/button/button.h"
#include "esphome/components/select/select.h"
#include "esphome/components/text_sensor/text_sensor.h"
#ifdef USE_LAP_OTA_GATEWAY
namespace esphome::lora_ota_controls {
using Gateway=lora_api_gateway::LoraApiGateway;
template<class G> class BasicOtaControls : public Component {
 public:
  struct Target {std::string board; lora_api_wire::ota::Target mac{};lora_api_wire::ota::PublicKey key{};uint64_t floor=0;uint32_t capacity=0;};
  void configure(G *g,std::function<bool()> consent,uint32_t upload,uint32_t fast){gateway_=g;consent_=std::move(consent);upload_=upload;fast_=fast;}
  void add_target(const std::string &board,uint64_t floor,uint32_t cap){if(targets_.size()<8)targets_.push_back({board,{},{},floor,cap});}
  void set_mac_byte(unsigned i,unsigned j,uint8_t v){if(i<targets_.size()&&j<6)targets_[i].mac[j]=v;}
  void set_key_byte(unsigned i,unsigned j,uint8_t v){if(i<targets_.size()&&j<65)targets_[i].key[j]=v;}
  void set_selector(select::Select *s){selector_=s;}
  void set_status(unsigned i,text_sensor::TextSensor *s){if(i<status_.size())status_[i]=s;}
  void set_result(text_sensor::TextSensor *s){result_=s;}
  float get_setup_priority()const override{return setup_priority::LATE;}
  void setup() override {
   if(!gateway_||targets_.empty()||!consent_||!gateway_->set_ota_control_consent(consent_)){mark_failed();report("Controls unavailable");return;}
   if(selector_)selector_->publish_state(size_t{0});
   report("Idle - explicit local consent required");publish();
  }
  void loop() override {if(!is_failed()&&uint32_t(millis()-last_)>=1000){last_=millis();publish();}}
  void choose(size_t i){
   if(is_failed()||!gateway_||i>=targets_.size()){report("Target refused");return;}
   const auto &t=targets_[i];const bool ok=gateway_->ota_control_select(t.board,t.mac,t.key,t.floor,t.capacity);
   if(ok&&selector_)selector_->publish_state(i);
   report(ok?"Target selected":"Target refused - check consent and job state");publish();
  }
  void press(unsigned i){
   if(is_failed()||!gateway_||i>unsigned(G::OtaAction::PrepareDeltaFast)){report("Action refused");return;}
   const bool ok=gateway_->ota_control_action(static_cast<typename G::OtaAction>(i),upload_,fast_);
   report(ok?"Request accepted - check actual state":"Request refused - check consent, health and state");publish();
  }
 private:
  void report(const char *s){if(result_)result_->publish_state(s);}
  void publish(){if(!gateway_)return;const auto values=gateway_->ota_control_status();for(unsigned i=0;i<values.size();++i)if(status_[i]&&(!published_||values[i]!=last_values_[i]))status_[i]->publish_state(values[i]);last_values_=values;published_=true;}
  G *gateway_=nullptr;std::function<bool()> consent_;std::vector<Target> targets_;select::Select *selector_=nullptr;
  std::array<text_sensor::TextSensor*,5> status_{};text_sensor::TextSensor *result_=nullptr;
  std::array<std::string,5> last_values_{};uint32_t upload_=0,fast_=0,last_=0;bool published_=false;
};
class OtaControls final : public BasicOtaControls<Gateway> {};
class OtaSelect final:public select::Select {public:explicit OtaSelect(OtaControls *p):p_(p){} protected:void control(size_t i)override{p_->choose(i);}private:OtaControls *p_;};
class OtaButton final:public button::Button {public:OtaButton(OtaControls *p,unsigned i):p_(p),i_(i){} protected:void press_action()override{p_->press(i_);}private:OtaControls *p_;unsigned i_;};
}
#endif
