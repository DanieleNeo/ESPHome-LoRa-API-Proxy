#include "lora_gateway_survey.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_random.h>
#include <driver/gpio.h>
namespace esphome::lora_gateway_survey {
static const char *const TAG="lora_gateway_survey";
using namespace lora_survey;
void GatewaySurvey::setup(){
 if(!gateway_||busy_gpio_<0||dio1_gpio_<0||!valid_plan(first_,last_,step_)){mark_failed();return;}
#if LAP_NATIVE_ASYNC
 publish("Unsupported shared driver; use standalone survey");mark_failed();return;
#endif
 boot_=esp_random();if(!boot_)boot_=1;readings_.reserve(samples_);bins_.reserve(MAX_BINS);
 for(auto *s:chunks_)if(s)s->publish_state("");
 publish("Gateway mode - idle");
}
bool GatewaySurvey::ready(){
 const auto t=millis();while(gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))){if(uint32_t(millis()-t)>=30)return false;delay(1);}return true;
}
bool GatewaySurvey::write(std::initializer_list<uint8_t> bytes){
#if LAP_NATIVE_ASYNC
 (void)bytes;return false;
#else
 if(!gateway_->survey_owned()||bytes.size()==0)return false;
 switch(*bytes.begin()){case 0x80:case 0x08:case 0x02:case 0x8b:case 0x86:case 0x82:break;default:return false;}
 if(!ready())return false;
 auto *r=gateway_->survey_radio();r->enable();for(auto x:bytes)r->transfer_byte(x);r->disable();delayMicroseconds(2);return ready();
#endif
}
bool GatewaySurvey::sample(uint8_t &raw){
#if LAP_NATIVE_ASYNC
 (void)raw;return false;
#else
 if(!gateway_->survey_owned()||!ready())return false;
 auto *r=gateway_->survey_radio();r->enable();r->transfer_byte(0x15);const auto status=r->transfer_byte(0);raw=r->transfer_byte(0);r->disable();
 const auto cmd=(status>>1)&7;return (status&0x70)==0x50&&cmd!=3&&cmd!=4&&cmd!=5;
#endif
}
bool GatewaySurvey::acquire(){
 if(gpio_get_level(static_cast<gpio_num_t>(dio1_gpio_))||gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))||!gateway_->survey_acquire())return false;
 lease_=millis();
 // No second SPI client and no reset during acquisition. Mask DIO IRQ before scanning;
 // the legacy driver loop returns immediately while DIO1 is low.
 if(!write({0x80,0})||!write({0x08,0,0,0,0,0,0,0,0})||!write({0x02,0xff,0xff})||!write({0x8b,7,bw_,1,0})){fail("Survey setup failed");return false;}
 return true;
}
bool GatewaySurvey::tune_bin(){const auto f=pll_word(frequency_);return write({0x80,0})&&write({0x02,0xff,0xff})&&write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff});}
bool GatewaySurvey::release(){
 tuned_=false;readings_.clear();
 if(!gateway_->survey_owned())return true;
 // Restore native cached PHY and all board-specific RX/TX parameters; verify RX
 // before unblocking the transport. If restoration fails, keep TX inhibited.
 uint8_t raw=0;
 if(!gateway_->survey_restore()||!sample(raw)){restore_pending_=true;due_=millis()+5000;publish("Radio restore failed - transport paused; retrying");ESP_LOGE(TAG,"Radio restore failed; gateway Wi-Fi remains available");return false;}
 gateway_->survey_finish();restore_pending_=false;return true;
}
void GatewaySurvey::fail(const char *reason){running_=false;bins_.clear();ESP_LOGE(TAG,"%s",reason);if(release())publish(reason);}
void GatewaySurvey::start(bool single){
 if(is_failed()||running_||restore_pending_)return;
 bins_.clear();readings_.clear();frequency_=first_;due_=millis();tuned_=false;single_=single;running_=true;publish(single?"Single sweep - waiting for radio":"Hybrid - waiting for radio");
}
void GatewaySurvey::stop(){if(is_failed())return;running_=false;bins_.clear();if(release())publish("Gateway mode - idle");}
void GatewaySurvey::loop(){
 if(is_failed()||int32_t(millis()-due_)<0)return;
 if(restore_pending_){if(release())publish("Gateway mode - restored after error");return;}
 if(!running_)return;
 if(!gateway_->survey_owned()){
  if(!acquire()){if(running_)due_=millis()+100;return;}
  publish(single_?"Single sweep - radio reserved":"Hybrid - scanning slice");
 }
 // Short hybrid leases leave room for traffic. Single sweep is bounded and
 // aborts rather than holding the radio indefinitely.
 if(gateway_->survey_should_yield()){
  if(single_){fail("Single sweep interrupted by network command");return;}
  if(!release()){running_=false;return;}if(status_)status_->publish_state("Hybrid - gateway interval; "+std::to_string(bins_.size())+"/"+std::to_string((last_-first_)/step_+1)+" bins");due_=millis()+1500;return;
 }
 if(uint32_t(millis()-lease_)>=(single_?20000u:750u)){
  if(single_){fail("Single sweep exceeded 20 s; use Hybrid or narrow the span");return;}
  if(!release()){running_=false;return;}if(status_)status_->publish_state("Hybrid - gateway interval; "+std::to_string(bins_.size())+"/"+std::to_string((last_-first_)/step_+1)+" bins");due_=millis()+1500;return;
 }
 if(!tuned_){if(!tune_bin()){fail("Survey retune failed");return;}tuned_=true;due_=millis()+settle_;return;}
 uint8_t raw=0;if(!sample(raw)){fail("Survey RSSI read failed");return;}
 readings_.push_back(raw);due_=millis()+spacing_;if(readings_.size()<samples_)return;
 bins_.push_back(summarize(readings_,threshold_));readings_.clear();tuned_=false;
 if(frequency_!=last_){frequency_+=step_;return;}
 if(!release()){running_=false;return;}
 if(++seq_==0)++seq_;
 for(unsigned i=0;i<chunks_.size();++i)if(chunks_[i])chunks_[i]->publish_state(encode_chunk(boot_,seq_,first_,step_,bins_,i));
 ESP_LOGD(TAG,"Sweep %u complete; %u bins",unsigned(seq_),unsigned(bins_.size()));bins_.clear();frequency_=first_;
 if(single_){running_=false;publish("Gateway mode - sweep complete");}else{publish("Hybrid - gateway interval");due_=millis()+std::max<uint32_t>(1500,pause_);}
}
void GatewaySurvey::dump_config(){ESP_LOGCONFIG(TAG,"Shared gateway survey 0.5.2-alpha2: %u-%u kHz; RX only",unsigned(first_),unsigned(last_));}
}
