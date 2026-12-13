#include "lora_gateway_survey.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_random.h>
#include <esp_timer.h>
#include <esp_system.h>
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
 if(!bench_active_){const auto t=millis();while(gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))){if(uint32_t(millis()-t)>=30)return false;delay(1);}return true;}
 const auto t=esp_timer_get_time();const bool fast=rf_bench::CASES[bench_case_].micro_busy;
 while(gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))){if(esp_timer_get_time()-t>=30000)return false;if(fast)delayMicroseconds(10);else delay(1);}
 bench_metrics_.stats[rf_bench::BUSY].add(esp_timer_get_time()-t);return true;
}
bool GatewaySurvey::write(std::initializer_list<uint8_t> bytes){
#if LAP_NATIVE_ASYNC
 (void)bytes;return false;
#else
 if(!gateway_->survey_owned()||bytes.size()==0)return false;
 switch(*bytes.begin()){case 0x80:case 0x08:case 0x02:case 0x8b:case 0x86:case 0x82:break;case 0x8a:case 0x8c:if(!bench_active_)return false;break;default:return false;}
 const auto t=bench_active_?esp_timer_get_time():0;
 if(!ready())return false;
 auto *r=gateway_->survey_radio();const auto spi=bench_active_?esp_timer_get_time():0;r->enable();for(auto x:bytes)r->transfer_byte(x);r->disable();
 if(bench_active_)bench_metrics_.stats[rf_bench::SPI].add(esp_timer_get_time()-spi);
 delayMicroseconds(2);const bool ok=ready();
 if(bench_active_){const auto m=rf_bench::opcode_metric(*bytes.begin());if(m!=rf_bench::COUNT)bench_metrics_.stats[m].add(esp_timer_get_time()-t);}
 return ok;
#endif
}
bool GatewaySurvey::sample(uint8_t &raw){
#if LAP_NATIVE_ASYNC
 (void)raw;return false;
#else
 const auto t=bench_active_?esp_timer_get_time():0;
 if(!gateway_->survey_owned()||!ready())return false;
 auto *r=gateway_->survey_radio();const auto spi=bench_active_?esp_timer_get_time():0;r->enable();r->transfer_byte(0x15);const auto status=r->transfer_byte(0);raw=r->transfer_byte(0);r->disable();
 if(bench_active_){const auto end=esp_timer_get_time();bench_metrics_.stats[rf_bench::SPI].add(end-spi);bench_metrics_.stats[rf_bench::RSSI].add(end-t);}
 const auto cmd=(status>>1)&7;return (status&0x70)==0x50&&cmd!=3&&cmd!=4&&cmd!=5;
#endif
}
bool GatewaySurvey::acquire(){
 if(gpio_get_level(static_cast<gpio_num_t>(dio1_gpio_))||gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))||!gateway_->survey_acquire())return false;
 // Hold exclusive ownership across every sweep and inter-sweep delay.
 // No second SPI client and no reset during acquisition. Mask DIO IRQ before scanning;
 // the legacy driver loop returns immediately while DIO1 is low.
 if(!write({0x80,0})||!write({0x08,0,0,0,0,0,0,0,0})||!write({0x02,0xff,0xff})||!write({0x8b,7,bw_,1,0})){fail("Survey setup failed");return false;}
 return true;
}
bool GatewaySurvey::tune_bin(){const auto f=pll_word(frequency_);return write({0x80,0})&&write({0x02,0xff,0xff})&&write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff});}
bool GatewaySurvey::release(){
 tuned_=false;readings_.clear();bench_fast_loop_.stop();bench_active_=false;
 if(!gateway_->survey_owned()){bench_verify_restore_=false;return true;}
 // Restore native cached PHY and all board-specific RX/TX parameters; verify RX
 // before unblocking the transport. If restoration fails, keep TX inhibited.
 uint8_t raw=0;
 if(!gateway_->survey_restore()||!sample(raw)||(bench_verify_restore_&&!bench_packet_type(1))){restore_pending_=true;due_=millis()+5000;publish("Radio restore failed - transport paused; retrying");ESP_LOGE(TAG,"Radio restore failed; gateway Wi-Fi remains available");return false;}
 gateway_->survey_finish();restore_pending_=false;bench_verify_restore_=false;return true;
}
void GatewaySurvey::fail(const char *reason){if(bench_active_){bench_end(reason);return;}running_=false;bins_.clear();ESP_LOGE(TAG,"%s",reason);if(release())publish(reason);}
void GatewaySurvey::start(bool single){
 if(is_failed()||running_||restore_pending_)return;
 bins_.clear();readings_.clear();frequency_=first_;started_=due_=progress_due_=millis();tuned_=false;single_=single;running_=true;publish("Monitor requested - waiting for radio");
}
void GatewaySurvey::stop(){if(is_failed())return;if(bench_active_){bench_end("stopped");return;}running_=false;bins_.clear();if(release())publish("Gateway mode - idle");}
void GatewaySurvey::loop(){
 if(is_failed())return;
 const auto now=millis();
 if(restore_pending_){if(int32_t(now-due_)>=0&&release())publish("Gateway mode - restored after error");return;}
 if(!running_)return;
 if(bench_active_){bench_loop();return;}
 // Absolute deadline includes acquisition wait and all inter-sweep delays.
 if(uint32_t(now-started_)>=timeout_ms_){running_=false;bins_.clear();if(release())publish("Gateway mode - monitor safety timeout");return;}
 if(int32_t(now-due_)<0)return;
 if(!gateway_->survey_owned()){
  if(!acquire()){if(running_)due_=millis()+100;return;}
  publish(single_?"Monitor - single sweep":"Monitor - continuous RX only");
 }
 if(int32_t(now-progress_due_)>=0){
  if(status_)status_->publish_state(std::string(single_?"Monitor - single sweep; ":"Monitor - spectrum; ")+std::to_string(bins_.size())+"/"+std::to_string((last_-first_)/step_+1)+" bins; "+std::to_string((timeout_ms_-uint32_t(now-started_)+999u)/1000u)+" s remaining");
  progress_due_=now+1000u;
 }
 if(!tuned_){if(!tune_bin()){fail("Survey retune failed");return;}tuned_=true;due_=millis()+settle_;return;}
 uint8_t raw=0;if(!sample(raw)){fail("Survey RSSI read failed");return;}
 readings_.push_back(raw);due_=millis()+spacing_;if(readings_.size()<samples_)return;
 bins_.push_back(summarize(readings_,threshold_));readings_.clear();tuned_=false;
 if(frequency_!=last_){frequency_+=step_;return;}
 if(++seq_==0)++seq_;
 for(unsigned i=0;i<chunks_.size();++i)if(chunks_[i])chunks_[i]->publish_state(encode_chunk(boot_,seq_,first_,step_,bins_,i));
 ESP_LOGD(TAG,"Sweep %u complete; %u bins",unsigned(seq_),unsigned(bins_.size()));bins_.clear();frequency_=first_;
 if(single_){running_=false;if(release())publish("Gateway mode - sweep complete");}else{publish("Monitor - sweep complete; RX only");due_=millis()+pause_;}
}
void GatewaySurvey::dump_config(){ESP_LOGCONFIG(TAG,"Shared gateway survey 0.5.2-alpha3-rfbench1: %u-%u kHz; RX only",unsigned(first_),unsigned(last_));}
}

namespace esphome::lora_gateway_survey {
// This experiment is deliberately separate from the production survey state.
// Acquisition uses the existing gateway lease and native SPI owner only.
void GatewaySurvey::start_benchmark(){
 if(is_failed()||running_||restore_pending_)return;
 bench_active_=true;bench_verify_restore_=true;bench_reporting_=false;bench_configured_=false;bench_tuned_=false;bench_case_=bench_repeat_=0;
 bench_metrics_={};bench_readings_.clear();bench_bins_.clear();bench_readings_.reserve(32);bench_bins_.reserve(rf_bench::BINS);
 started_=due_=millis();running_=true;
 publish("RF benchmark - waiting for radio");
 ESP_LOGI(TAG,"RF_BENCH_BEGIN version=1 plan=863000:870000:50 bins=141 cases=%u runs=%u deadline_s=180 heap_free=%lu RX_ONLY",unsigned(rf_bench::CASES.size()),rf_bench::total_runs(),(unsigned long)esp_get_free_heap_size());
}
bool GatewaySurvey::bench_packet_type(uint8_t expected){
#if LAP_NATIVE_ASYNC
 (void)expected;return false;
#else
 if(!gateway_->survey_owned()||!ready())return false;
 auto *r=gateway_->survey_radio();r->enable();r->transfer_byte(0x11);const auto status=r->transfer_byte(0);const auto type=r->transfer_byte(0);r->disable();
 const auto cmd=(status>>1)&7;const auto mode=status&0x70;return (mode==0x20||mode==0x30||mode==0x50)&&cmd!=3&&cmd!=4&&cmd!=5&&type==expected;
#endif
}
bool GatewaySurvey::bench_setup_case(){
 using namespace rf_bench;
 const auto &c=CASES[bench_case_];
 // Keep the previous native configuration cached: restore() resets and configures
 // the full operational LoRa PHY, including IRQ and RF-switch configuration.
 if(!write({0x80,uint8_t(c.xosc)})||!write({0x8a,uint8_t(c.gfsk?0:1)}))return false;
 if(c.gfsk){
  // 20 kbit/s, 5 kHz deviation, no shaping, RX BW 58.6 kHz.
  // Explicit fixed-length GFSK packet configuration, no sync/address/CRC/whitening.
  // Packet decoding is not used. IRQ routing remains disabled by acquire().
  if(!write({0x8b,0x00,0xc8,0x00,0x00,0x0c,0x00,0x14,0x7b})||
     !write({0x8c,0x00,0x20,0x00,0x00,0x00,0x00,0xff,0x01,0x00}))return false;
 }else if(!write({0x8b,7,3,1,0}))return false;
 if(!bench_packet_type(c.gfsk?0:1))return false;
 if(c.fast)bench_fast_loop_.start();else bench_fast_loop_.stop();
 bench_frequency_=FIRST;bench_tuned_=false;bench_readings_.clear();bench_bins_.clear();bench_metrics_={};
 bench_started_=bench_due_=esp_timer_get_time();bench_last_exit_=0;bench_configured_=true;
 return true;
}
bool GatewaySurvey::bench_step(){
 using namespace rf_bench;
 const auto &c=CASES[bench_case_];
 const auto now=esp_timer_get_time();if(now<bench_due_)return true;
 if(!bench_tuned_){
  bench_bin_started_=now;const auto f=lora_survey::pll_word(bench_frequency_);
  if(!write({0x80,uint8_t(c.xosc)})||!write({0x02,0xff,0xff})||!write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})||!write({0x82,0xff,0xff,0xff}))return false;
  const auto t=esp_timer_get_time();bench_metrics_.stats[RETUNE].add(t-now);bench_metrics_.rx_ready=t;bench_metrics_.last_sample=0;
  bench_tuned_=true;bench_due_=t+c.settle_us;return true;
 }
 uint8_t raw=0;const auto begin=esp_timer_get_time();if(!sample(raw))return false;
 const auto t=esp_timer_get_time();
 if(bench_readings_.empty())bench_metrics_.stats[SETTLE].add(begin-bench_metrics_.rx_ready);
 else bench_metrics_.stats[SPACING].add(begin-bench_metrics_.last_sample);
 bench_metrics_.last_sample=t;bench_readings_.push_back(raw);bench_due_=t+c.spacing_us;
 if(bench_readings_.size()<c.samples)return true;
 bench_bins_.push_back(lora_survey::summarize(bench_readings_,threshold_));bench_readings_.clear();
 const auto end=esp_timer_get_time();bench_metrics_.stats[STATS].add(end-t);bench_metrics_.stats[BIN].add(end-bench_bin_started_);
 bench_tuned_=false;if(bench_frequency_!=LAST)bench_frequency_+=STEP;
 return true;
}
void GatewaySurvey::bench_report(){
 bench_elapsed_=esp_timer_get_time()-bench_started_;bench_fast_loop_.stop();
 bench_reporting_=true;bench_report_index_=0;bench_report_due_=millis();bench_report_started_=esp_timer_get_time();
}
void GatewaySurvey::bench_report_step(){
 using namespace rf_bench;
 if(int32_t(millis()-bench_report_due_)<0)return;
 const auto &c=CASES[bench_case_];const unsigned i=bench_report_index_++;
 // Pace log lines outside acquisition timing so the native API can drain its
 // logger buffer. No benchmark frames enter the ordinary Lovelace history.
 if(i==0){ESP_LOGI(TAG,"RF_BENCH_RESULT case=%s repeat=%u bins=%u samples=%u elapsed_us=%lu settle_us=%u spacing_us=%u bw_hz=%u heap_free=%lu",c.name,bench_repeat_+1,unsigned(bench_bins_.size()),c.samples,(unsigned long)bench_elapsed_,c.settle_us,c.spacing_us,c.gfsk?58600u:62500u,(unsigned long)esp_get_free_heap_size());}
 else if(i<=COUNT){const auto &s=bench_metrics_.stats[i-1];ESP_LOGI(TAG,"RF_BENCH_METRIC case=%s repeat=%u metric=%s n=%u min_us=%lu mean_us=%lu max_us=%lu total_us=%llu",c.name,bench_repeat_+1,NAMES[i-1],unsigned(s.n),(unsigned long)s.min,(unsigned long)s.avg(),(unsigned long)s.max,(unsigned long long)s.total);}
 else if(i<=COUNT+lora_survey::CHUNKS){const unsigned chunk=i-COUNT-1;const auto data=lora_survey::encode_chunk(boot_,bench_repeat_+1,FIRST,STEP,bench_bins_,chunk);ESP_LOGI(TAG,"RF_BENCH_TRACE case=%s repeat=%u chunk=%u data=%s",c.name,bench_repeat_+1,chunk+1,data.c_str());}
 else{
  ESP_LOGI(TAG,"RF_BENCH_REPORT case=%s repeat=%u paced_report_us=%lu",c.name,bench_repeat_+1,(unsigned long)(esp_timer_get_time()-bench_report_started_));
  bench_reporting_=false;bench_configured_=false;
  if(++bench_repeat_>=c.repeats){bench_repeat_=0;++bench_case_;}
  if(bench_case_==CASES.size())bench_end("complete");
  return;
 }
 bench_report_due_=millis()+30;
}
void GatewaySurvey::bench_end(const char *reason){
 running_=false;bench_fast_loop_.stop();bench_active_=false;bench_configured_=false;bench_reporting_=false;
 bench_readings_.clear();bench_bins_.clear();const auto t=esp_timer_get_time();
 const bool restored=release();
 ESP_LOGI(TAG,"RF_BENCH_END reason=%s restore_ok=%u restore_us=%lu heap_free=%lu",reason,unsigned(restored),(unsigned long)(esp_timer_get_time()-t),(unsigned long)esp_get_free_heap_size());
 if(restored&&status_)status_->publish_state(std::string("Gateway mode - RF benchmark ")+reason+" (see logs)");
}
void GatewaySurvey::bench_loop(){
 using namespace rf_bench;
 const auto now=millis();if(uint32_t(now-started_)>=180000u){bench_end("timeout");return;}
 if(!gateway_->survey_owned()){
  if(int32_t(now-due_)<0)return;
  if(!acquire()){if(running_)due_=millis()+100;return;}
 }
 if(bench_reporting_){bench_report_step();return;}
 if(!bench_configured_){
  if(!bench_setup_case()){bench_end("setup_error");return;}
  if(status_)status_->publish_state(std::string("RF benchmark - ")+CASES[bench_case_].name+" / "+std::to_string(bench_repeat_+1));
  // Exclude status publication and setup from the acquisition interval.
  bench_started_=bench_due_=esp_timer_get_time();return;
 }
 const auto slice=esp_timer_get_time();if(bench_last_exit_)bench_metrics_.stats[GAP].add(slice-bench_last_exit_);
 const bool fast=CASES[bench_case_].fast;
 do{
  const auto t=esp_timer_get_time();
  if(t<bench_due_){
   if(!fast||bench_due_-t>1000||bench_due_-slice>=SLICE_US)break;
   delayMicroseconds(uint32_t(bench_due_-t));
  }
  if(!bench_step()){bench_end("read_or_retune_error");return;}
  if(bench_bins_.size()==BINS){
   bench_metrics_.stats[SLICE].add(esp_timer_get_time()-slice);bench_report();
   return;
  }
 }while(fast&&esp_timer_get_time()-slice<SLICE_US);
 bench_last_exit_=esp_timer_get_time();bench_metrics_.stats[SLICE].add(bench_last_exit_-slice);
}
}
