#include "lora_survey.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_random.h>
namespace esphome::lora_survey {
static const char *const TAG="lora_survey";
bool LoraSurvey::wait_ready(){
 const uint32_t begin=millis();while(busy_->digital_read()){if(uint32_t(millis()-begin)>=30)return false;delay(1);}return true;
}
// Deliberate opcode allowlist: this component cannot issue SetTx, CAD-to-TX,
// PA commands, CW or continuous preamble commands. No protocol TX path exists.
bool LoraSurvey::write(std::initializer_list<uint8_t> bytes){
 if(bytes.size()==0)return false;
 switch(*bytes.begin()){case 0x80:case 0x96:case 0x97:case 0x9d:case 0x89:case 0x98:case 0x8a:case 0x8b:case 0x8c:case 0x8f:case 0x08:case 0x02:case 0x86:case 0x82:break;default:return false;}
 if(!wait_ready())return false;
 enable();for(auto x:bytes)transfer_byte(x);disable();delayMicroseconds(2);return wait_ready();
}
void LoraSurvey::fault(const char *reason){running_=false;tuned_=false;if(rst_)rst_->digital_write(false);publish(reason);ESP_LOGE(TAG,"%s",reason);mark_failed();}
void LoraSurvey::setup(){
 if(!rst_||!busy_||!valid_plan(first_,last_,step_)){mark_failed();return;}
 spi_setup();busy_->setup();rst_->setup();rst_->digital_write(false);delay(10);rst_->digital_write(true);delay(10);
 if(!write({0x80,0})||!write({0x96,uint8_t(dcdc_?1:0)})){fault("Radio setup failed");return;}
 // DIO3 TCXO startup time: 5 ms = 320 units of 15.625 us.
 if(tcxo_>=0&&!write({0x97,uint8_t(tcxo_),0,1,64})){fault("TCXO setup failed");return;}
 if(!write({0x9d,uint8_t(rf_switch_)})||!write({0x89,0x7f})||!write({0x98,0xd7,0xdb})||!write({0x8a,1})||!write({0x8b,7,bw_,1,0})||!write({0x8c,0,8,0,255,1,0})||!write({0x8f,0,0})||!write({0x08,0,0,0,0,0,0,0,0})){fault("RX configuration failed");return;}
 boot_=esp_random();if(!boot_)boot_=1;readings_.reserve(samples_);bins_.reserve(MAX_BINS);for(auto *s:chunks_)if(s)s->publish_state("");publish("Idle - receive only");
}
bool LoraSurvey::tune(uint32_t khz){
 const auto f=pll_word(khz);
 return write({0x80,0})&&write({0x02,0xff,0xff})&&write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff});
}
bool LoraSurvey::sample(uint8_t &raw){
 if(!wait_ready())return false;
 enable();transfer_byte(0x15);const auto status=transfer_byte(0);raw=transfer_byte(0);disable();
 // Reject disconnected SPI, invalid command status or a chip not in RX.
 const auto cmd=(status>>1)&7;return (status&0x70)==0x50&&cmd!=3&&cmd!=4&&cmd!=5;
}
void LoraSurvey::start(){if(is_failed()||running_)return;bins_.clear();readings_.clear();frequency_=first_;due_=millis();tuned_=false;running_=true;publish("Scanning - receive only");}
void LoraSurvey::stop(){if(is_failed())return;running_=false;tuned_=false;if(!write({0x80,0})){fault("Standby failed");return;}publish("Idle - receive only");}
void LoraSurvey::loop(){
 if(!running_||is_failed()||int32_t(millis()-due_)<0)return;
 if(!tuned_){if(!tune(frequency_)){fault("RX retune failed");return;}tuned_=true;due_=millis()+settle_;return;}
 uint8_t raw;if(!sample(raw)){fault("RSSI read failed or radio not in RX");return;}
 readings_.push_back(raw);due_=millis()+spacing_;if(readings_.size()<samples_)return;
 bins_.push_back(summarize(readings_,threshold_));readings_.clear();tuned_=false;
 if(frequency_!=last_){frequency_+=step_;return;}
 if(!write({0x80,0})){fault("Standby failed");return;}
 if(++seq_==0)++seq_;
 for(unsigned i=0;i<chunks_.size();++i)if(chunks_[i])chunks_[i]->publish_state(encode_chunk(boot_,seq_,first_,step_,bins_,i));
 ESP_LOGD(TAG,"Sweep %u complete; %u bins",unsigned(seq_),unsigned(bins_.size()));bins_.clear();frequency_=first_;due_=millis()+pause_;
}
void LoraSurvey::dump_config(){ESP_LOGCONFIG(TAG,"Passive LoRa Survey 0.5.2-alpha1-fix1: %u-%u kHz, step %u kHz, %u samples per bin; TX disabled",unsigned(first_),unsigned(last_),unsigned(step_),samples_);}
}
