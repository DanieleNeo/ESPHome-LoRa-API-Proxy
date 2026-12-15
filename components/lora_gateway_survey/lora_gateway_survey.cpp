#include "lora_gateway_survey.h"
#include "site_classifier.h"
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
 boot_=esp_random();if(!boot_)boot_=1;readings_.reserve(64);bins_.reserve(MAX_BINS);latest_.reserve(MAX_BINS);hold_.reserve(MAX_BINS);
 for(auto *s:chunks_)if(s)s->publish_state("");
 for(auto *h:hold_chunks_)if(h)h->publish_state("");
 publish_controls();if(performance_)performance_->publish_state("Idle");
 if(site_summary_)site_summary_->publish_state("Not run");
 for(auto *r:site_results_)if(r)r->publish_state("Not measured");
 publish("Gateway mode - idle");
}
bool GatewaySurvey::ready(){
 if(!bench_active_&&!monitor_configured_&&!site_active_){const auto t=millis();while(gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))){if(uint32_t(millis()-t)>=30)return false;delay(1);}return true;}
 const auto t=esp_timer_get_time();const bool fast=!bench_active_||rf_bench::CASES[bench_case_].micro_busy;
 while(gpio_get_level(static_cast<gpio_num_t>(busy_gpio_))){if(esp_timer_get_time()-t>=30000)return false;if(fast)delayMicroseconds(10);else delay(1);}
 if(bench_active_)bench_metrics_.stats[rf_bench::BUSY].add(esp_timer_get_time()-t);
 return true;
}
bool GatewaySurvey::write(std::initializer_list<uint8_t> bytes){
#if LAP_NATIVE_ASYNC
 (void)bytes;return false;
#else
 if(!gateway_->survey_owned()||bytes.size()==0)return false;
 switch(*bytes.begin()){case 0x80:case 0x08:case 0x02:case 0x8b:case 0x86:case 0x82:break;case 0x0d:if(!site_active_||bytes.size()!=5||*(bytes.begin()+1)!=0x07||*(bytes.begin()+2)!=0x40)return false;break;case 0x8a:case 0x8c:if(!bench_active_&&!monitor_configured_&&!site_active_)return false;break;default:return false;}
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
bool GatewaySurvey::tune_bin(){const auto f=pll_word(frequency_);return write({0x80,1})&&write({0x02,0xff,0xff})&&write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff});}
bool GatewaySurvey::release(){
 tuned_=false;readings_.clear();bench_fast_loop_.stop();monitor_fast_loop_.stop();monitor_configured_=false;bench_active_=false;
 if(!gateway_->survey_owned()){bench_verify_restore_=false;return true;}
 // Restore native cached PHY and all board-specific RX/TX parameters; verify RX
 // before unblocking the transport. If restoration fails, keep TX inhibited.
 uint8_t raw=0;
 if(!gateway_->survey_restore()||!sample(raw)||(bench_verify_restore_&&!bench_packet_type(1))){restore_pending_=true;due_=millis()+5000;publish("Radio restore failed - transport paused; retrying");ESP_LOGE(TAG,"Radio restore failed; gateway Wi-Fi remains available");return false;}
 gateway_->survey_finish();restore_pending_=false;bench_verify_restore_=false;return true;
}
void GatewaySurvey::fail(const char *reason){if(bench_active_){bench_end(reason);return;}if(site_active_){site_end(reason);return;}running_=false;bins_.clear();ESP_LOGE(TAG,"%s",reason);if(release())publish(reason);}
void GatewaySurvey::publish_controls(){
 const float values[]={float(first_),float(last_),float(step_),-float(threshold_)/2,float(timeout_ms_/1000u),float(fps_)};
 for(unsigned i=0;i<controls_.size();++i)if(controls_[i])controls_[i]->publish_state(values[i]);
 if(profile_select_)profile_select_->publish_state(size_t(profile_));
 if(bw_select_)bw_select_->publish_state(size_t(bandwidth_));
}
void GatewaySurvey::control(unsigned index,float value){
 if(is_failed()||running_||restore_pending_||!std::isfinite(value)||value< -127.0f||value>870000.0f||index>=controls_.size()){publish_controls();return;}
 const long v=std::lround(value);
 switch(index){case 0:if(v>=863000&&v<=870000)first_=uint32_t(v);break;
 case 1:if(v>=863000&&v<=870000)last_=uint32_t(v);break;
 case 2:if(v>=25&&v<=500)step_=uint32_t(v);break;
 case 3:if(v>=-127&&v<=-1)threshold_=uint8_t(-2*v);break;
 case 4:if(v>=30&&v<=1800)timeout_ms_=uint32_t(v)*1000u;break;
 case 5:if(v>=1&&v<=5)fps_=unsigned(v);break;}
 publish_controls();publish(valid_plan(first_,last_,step_)?"Gateway mode - survey settings staged":"Gateway mode - invalid range/alignment or >144 bins");
}
void GatewaySurvey::choose_profile(size_t index){if(!is_failed()&&!running_&&!restore_pending_&&index<fast_survey::PROFILES.size())profile_=unsigned(index);publish_controls();}
void GatewaySurvey::choose_bw(size_t index){if(!is_failed()&&!running_&&!restore_pending_&&index<fast_survey::BW.size())bandwidth_=unsigned(index);publish_controls();}
void GatewaySurvey::start(bool single){
 if(is_failed()||running_||restore_pending_)return;
 if(!valid_plan(first_,last_,step_)||profile_>=fast_survey::PROFILES.size()||bandwidth_>=fast_survey::BW.size()||fps_<1||fps_>5){publish("Gateway mode - invalid survey settings");return;}
 const auto p=fast_survey::PROFILES[profile_];monitor_samples_=p.samples;monitor_settle_=p.settle_us;monitor_spacing_=p.spacing_us;
 // Only 58.6 kHz was measured by RF-BENCH1. Use conservative settling on other bandwidths.
 if(bandwidth_!=1)monitor_settle_=std::max<uint32_t>(monitor_settle_,1000u);
 bins_.clear();latest_.clear();hold_.assign((last_-first_)/step_+1,255);readings_.clear();frequency_=first_;
 started_=due_=progress_due_=millis();last_publish_=perf_due_=started_;acquired_=published_=last_published_acquired_=0;last_frame_us_=0;
 tuned_=monitor_configured_=false;single_=single;running_=true;publish("Monitor requested - waiting for radio");
 if(performance_)performance_->publish_state("Waiting for radio");
}
void GatewaySurvey::stop(){if(is_failed())return;if(bench_active_){bench_end("stopped");return;}if(site_active_){site_end("stopped");return;}const bool was_running=running_;running_=false;bins_.clear();if(was_running)publish_performance();if(release())publish("Gateway mode - idle");}
bool GatewaySurvey::configure_monitor(){
 // This is the same GFSK receive-only path qualified by RF-BENCH1.
 monitor_configured_=true;bench_verify_restore_=true;
 if(!write({0x80,1})||!write({0x8a,0})||!write({0x8b,0x00,0xc8,0x00,0x00,fast_survey::BW[bandwidth_],0x00,0x14,0x7b})||
    !write({0x8c,0x00,0x20,0x00,0x00,0x00,0x00,0xff,0x01,0x00})||!bench_packet_type(0))return false;
 monitor_fast_loop_.start();sweep_started_=monitor_due_=esp_timer_get_time();return true;
}
void GatewaySurvey::publish_performance(){
 if(performance_)performance_->publish_state(std::to_string(acquired_)+" acquired; "+std::to_string(published_)+" published; last acquisition "+std::to_string(last_frame_us_/1000)+" ms; BW "+std::to_string(fast_survey::BW_HZ[bandwidth_])+" Hz");
}
void GatewaySurvey::publish_frame(){
 if(latest_.empty())return;
 // Import only complete compatible monitor frames; never interpolate missing centres.
 if(gateway_&&monitor_samples_==8&&threshold_==190&&bandwidth_==1&&step_){
   lora_api_gateway::RfAggregation::Bins data{};bool complete=true;
   for(size_t i=0;i<lora_api_wire::OPERATING_CHANNELS.size();++i){auto f=lora_api_wire::OPERATING_CHANNELS[i];
     if(f<first_||(f-first_)%step_||(f-first_)/step_>=latest_.size()){complete=false;break;}
     const auto &b=latest_[(f-first_)/step_];data[i*4]=b.mean;data[i*4+1]=b.peak;data[i*4+2]=b.floor;data[i*4+3]=b.occupancy;
   }
   if(complete)gateway_->record_local_rf(data,millis());
 }

 if(++seq_==0)++seq_;
 for(unsigned i=0;i<chunks_.size();++i)if(chunks_[i])chunks_[i]->publish_state(encode_chunk(boot_,seq_,first_,step_,latest_,i));
 for(unsigned i=0;i<hold_chunks_.size();++i)if(hold_chunks_[i])hold_chunks_[i]->publish_state(fast_survey::encode_hold(boot_,seq_,first_,step_,hold_,i));
 ++published_;last_published_acquired_=acquired_;last_publish_=millis();
}
bool GatewaySurvey::monitor_step(){
 if(esp_timer_get_time()<monitor_due_)return true;
 if(!tuned_){if(!tune_bin())return false;tuned_=true;monitor_due_=esp_timer_get_time()+monitor_settle_;return true;}
 uint8_t raw=0;if(!sample(raw)){fail("Survey RSSI read failed");return false;}
 readings_.push_back(raw);monitor_due_=esp_timer_get_time()+monitor_spacing_;if(readings_.size()<monitor_samples_)return true;
 const auto b=fast_survey::summarize(readings_,threshold_);bins_.push_back(b);readings_.clear();tuned_=false;
 if(frequency_!=last_){frequency_+=step_;return true;}
 for(size_t i=0;i<bins_.size();++i)hold_[i]=std::min(hold_[i],bins_[i].peak);
 last_frame_us_=esp_timer_get_time()-sweep_started_;++acquired_;latest_.swap(bins_);bins_.clear();frequency_=first_;
 // Latest-frame publication is rate-limited independently; Max Hold includes all sweeps.
 if(single_)publish_frame();
 if(single_){running_=false;publish_performance();if(release())publish("Gateway mode - sweep complete");return true;}
 sweep_started_=monitor_due_=esp_timer_get_time();return true;
}
void GatewaySurvey::loop(){
 if(is_failed())return;
 const auto now=millis();
 if(restore_pending_){if(int32_t(now-due_)>=0&&release()){
  if(site_restore_pending_&&site_summary_)site_summary_->publish_state(site_end_reason_+"; operational restored after retry; candidate header evidence only");
  site_restore_pending_=false;publish("Gateway mode - restored after error");}return;}
 if(!running_)return;
 if(bench_active_){bench_loop();return;}
 if(site_active_){site_loop();return;}
 if(uint32_t(now-started_)>=timeout_ms_){running_=false;bins_.clear();publish_performance();if(release())publish("Gateway mode - monitor safety timeout");return;}
 if(!gateway_->survey_owned()){
  if(int32_t(now-due_)<0)return;
  if(!acquire()){if(running_)due_=millis()+100;return;}
  if(!configure_monitor()){fail("GFSK monitor setup failed");return;}
  publish(single_?"Monitor - single sweep":"Monitor - continuous RX only");sweep_started_=monitor_due_=esp_timer_get_time();
 }
 if(int32_t(now-progress_due_)>=0){
  if(status_)status_->publish_state(std::string(single_?"Monitor - single sweep; ":"Monitor - spectrum; ")+std::to_string(bins_.size())+"/"+std::to_string((last_-first_)/step_+1)+" bins; "+std::to_string((timeout_ms_-uint32_t(now-started_)+999u)/1000u)+" s remaining");
  progress_due_=now+1000u;
 }
 if(performance_&&uint32_t(now-perf_due_)>=1000u){publish_performance();perf_due_=now;}
 // Publish a coherent latest frame outside the time-bounded acquisition slice.
 if(acquired_!=last_published_acquired_&&(published_==0||uint32_t(now-last_publish_)>=1000u/fps_))publish_frame();
 const auto slice=esp_timer_get_time();
 do{
  const auto t=esp_timer_get_time();
  if(t<monitor_due_){if(monitor_due_-t>1000||monitor_due_-slice>=rf_bench::SLICE_US)break;delayMicroseconds(uint32_t(monitor_due_-t));}
  if(!monitor_step()){if(running_)fail("Survey retune failed");return;}
 }while(running_&&esp_timer_get_time()-slice<rf_bench::SLICE_US);
}
void GatewaySurvey::dump_config(){ESP_LOGCONFIG(TAG,"Shared gateway survey 0.5.3-alpha2: %u-%u kHz; GFSK RX only",unsigned(first_),unsigned(last_));}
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

namespace esphome::lora_gateway_survey {
// Site survey reads only a bounded clear header from successful RX events.
// No decrypted payload, device identity, raw frame or keys are published.
void GatewaySurvey::start_site(){
 if(is_failed()||running_||restore_pending_)return;
 site_active_=true;site_listening_=false;site_index_=site_round_=0;site_stats_={};site_profiles_={};
 running_=true;started_=due_=millis();site_restore_pending_=false;site_end_reason_.clear();
 for(auto *r:site_results_)if(r)r->publish_state("Not measured");
 if(site_summary_)site_summary_->publish_state("Running - waiting for radio");
 publish("Monitor - site survey waiting for radio");
}
bool GatewaySurvey::site_read(uint8_t opcode,uint8_t *data,unsigned len){
#if LAP_NATIVE_ASYNC
 (void)opcode;(void)data;(void)len;return false;
#else
 if(!site_active_||!gateway_->survey_owned()||!(((opcode==0x12||opcode==0x13)&&len==2)||(opcode==0x14&&len==3))||!ready())return false;
 auto *r=gateway_->survey_radio();r->enable();r->transfer_byte(opcode);const auto status=r->transfer_byte(0);for(unsigned i=0;i<len;++i)data[i]=r->transfer_byte(0);r->disable();
 const auto mode=status&0x70,cmd=(status>>1)&7;return mode==0x50&&cmd!=3&&cmd!=4&&cmd!=5;
#endif
}
bool GatewaySurvey::site_buffer(uint8_t offset,uint8_t *data,unsigned len){
#if LAP_NATIVE_ASYNC
 (void)offset;(void)data;(void)len;return false;
#else
 // ReadBuffer is permitted only while a passive Site Survey owns the radio.
 if(!site_active_||!gateway_->survey_owned()||!len||len>18||!ready())return false;
 if(unsigned(offset)+len>256u){const unsigned first=256u-offset;return site_buffer(offset,data,first)&&site_buffer(0,data+first,len-first);}
 auto *r=gateway_->survey_radio();r->enable();r->transfer_byte(0x1e);r->transfer_byte(offset);const auto status=r->transfer_byte(0);
 for(unsigned i=0;i<len;++i)data[i]=r->transfer_byte(0);
 r->disable();const auto cmd=(status>>1)&7;return (status&0x70)==0x50&&cmd!=3&&cmd!=4&&cmd!=5;
#endif
}
bool GatewaySurvey::site_classify(site_survey::Result &result){
 using namespace site_survey;
 const auto family=site_profiles_[site_index_].family;
 if(family==Family::Generic){++result.other;return true;}
 uint8_t meta[2]={},after[2]={},header[18]={};bool match=false;
 if(!site_read(0x13,meta,2)){++result.unread;return false;}
 const unsigned len=meta[0];const uint8_t offset=meta[1];
 if(family==Family::Proxy&&len>=18){
  if(!site_buffer(offset,header,18)){++result.unread;return false;}
  match=proxy_header(header,18,len);
 }else if(family==Family::Meshtastic&&len>=16){
  if(!site_buffer(offset,header,16)){++result.unread;return false;}
  match=meshtastic_header(header,16,len);
 }else if(family==Family::MeshCore&&len>=2){
  if(!site_buffer(offset,header,1)){++result.unread;return false;}
  const unsigned path=meshcore_path_offset(header[0]);
  if(len>path){if(!site_buffer(uint8_t(offset+path),header+1,1)){++result.unread;return false;}match=meshcore_header(header[0],header[1],len);}
 }
 // Detect a changed RX buffer descriptor. Identical descriptors do not prove
 // that no new packet arrived, so the resulting evidence remains heuristic.
 if(!site_read(0x13,after,2)){++result.unread;return false;}
 if(meta[0]!=after[0]||meta[1]!=after[1]){++result.unread;return true;}
 if(match)++result.matched;else ++result.other;
 return true;
}
bool GatewaySurvey::site_sync(uint16_t &sync){
#if LAP_NATIVE_ASYNC
 (void)sync;return false;
#else
 if(!site_active_||!gateway_->survey_owned()||!ready())return false;
 auto *r=gateway_->survey_radio();r->enable();r->transfer_byte(0x1d);r->transfer_byte(0x07);r->transfer_byte(0x40);const auto status=r->transfer_byte(0);const auto hi=r->transfer_byte(0),lo=r->transfer_byte(0);r->disable();
 const auto cmd=(status>>1)&7;sync=uint16_t(uint16_t(hi)<<8|lo);const auto mode=status&0x70;return (mode==0x30||mode==0x20)&&cmd!=3&&cmd!=4&&cmd!=5&&sync!=0&&sync!=0xffff;
#endif
}
bool GatewaySurvey::site_tune(){
 const auto &p=site_profiles_[site_index_];const auto f=pll_word(p.khz);
 const uint8_t ldro=(uint64_t(1u<<p.sf)*1000000u/p.bw_hz>=16384u)?1:0;
 // Enable selected IRQ flags internally, never route any of them to DIO1.
 // Continuous RX in explicit header mode, standard IQ, CRC enabled.
 return write({0x80,1})&&write({0x8a,1})&&write({0x0d,0x07,0x40,uint8_t(p.sync>>8),uint8_t(p.sync)})&&
 write({0x8b,p.sf,p.bw,p.cr,ldro})&&write({0x8c,0,p.preamble,0,255,1,0})&&
 write({0x08,0,uint8_t(site_survey::IRQ_MASK),0,0,0,0,0,0})&&write({0x02,0xff,0xff})&&
 write({0x86,uint8_t(f>>24),uint8_t(f>>16),uint8_t(f>>8),uint8_t(f)})&&write({0x82,0xff,0xff,0xff})&&bench_packet_type(1);
}
bool GatewaySurvey::site_poll(){
 uint8_t bytes[3]={};if(!site_read(0x12,bytes,2))return false;
 const uint16_t flags=uint16_t(uint16_t(bytes[0])<<8|bytes[1]);
 if(flags==0xffff||(flags&0x0001))return false;
 if(!flags)return true;
 auto &r=site_stats_[site_index_];r.record(flags);
 if((flags&site_survey::RX_DONE)&&!(flags&(site_survey::HEADER_ERR|site_survey::CRC_ERR))){if(!site_read(0x14,bytes,3)){++r.unread;return false;}r.packet(bytes[0]);if(!site_classify(r)){ESP_LOGW(TAG,"SITE_SURVEY_HEADER_READ_ERROR slot=%u",site_index_+1);return false;}}
 return write({0x02,uint8_t(flags>>8),uint8_t(flags)});
}
void GatewaySurvey::site_publish(){
 for(unsigned i=0;i<site_results_.size();++i)if(site_results_[i]&&site_profiles_[i].name)site_results_[i]->publish_state(site_survey::report(site_profiles_[i],site_stats_[i],i));
}
void GatewaySurvey::site_end(const char *reason){
 if(site_listening_)site_stats_[site_index_].observed_ms+=uint32_t(millis()-site_visit_start_);
 site_listening_=false;running_=false;site_active_=false;
 const bool restored=release();site_publish();site_restore_pending_=!restored;site_end_reason_=reason;
 const std::string summary=std::string(reason)+(restored?"; operational restored":"; restore pending")+"; candidate header evidence only";
 if(site_summary_)site_summary_->publish_state(summary);
 if(restored)publish("Gateway mode - site survey ended");
 ESP_LOGI(TAG,"SITE_SURVEY_END %s",summary.c_str());
}
void GatewaySurvey::site_loop(){
 const auto now=millis();
 if(uint32_t(now-started_)>=site_dwell_ms_*site_survey::COUNT*site_survey::ROUNDS+30000u){site_end("timeout - partial");return;}
 if(!gateway_->survey_owned()){
  if(int32_t(now-due_)<0)return;
  if(!acquire()){if(running_)due_=millis()+100;return;}
  bench_verify_restore_=true;
  const auto p=gateway_->active_phy();uint16_t sync=0;
  if(!site_sync(sync)){site_end("sync read error");return;}
  site_profiles_=site_survey::profiles(p.khz,p.bw,p.sf,p.cr,p.preamble,sync);
  for(unsigned i=1;i<site_profiles_.size();++i)if(site_custom_[i].name)site_profiles_[i]=site_custom_[i];
  site_publish();
 }
 if(!site_listening_){
  if(!site_tune()){site_end("setup error");return;}
  site_visit_start_=site_poll_due_=millis();site_listening_=true;
  const auto state=std::string("Monitor - site survey ")+std::to_string(site_round_+1)+"/"+std::to_string(site_survey::ROUNDS)+"; "+site_profiles_[site_index_].name+"; slot "+std::to_string(site_index_+1);
  if(status_)status_->publish_state(state);
  if(site_summary_)site_summary_->publish_state(state);
  ESP_LOGI(TAG,"SITE_SURVEY_VISIT round=%u profile=%s",site_round_+1,site_profiles_[site_index_].name);
  return;
 }
 if(int32_t(now-site_poll_due_)>=0){if(!site_poll()){site_end("IRQ read error");return;}site_poll_due_=now+20;}
 if(uint32_t(now-site_visit_start_)>=site_dwell_ms_){
  site_stats_[site_index_].observed_ms+=uint32_t(now-site_visit_start_);site_listening_=false;
  if(site_results_[site_index_])site_results_[site_index_]->publish_state(site_survey::report(site_profiles_[site_index_],site_stats_[site_index_],site_index_));
  if(++site_index_==site_survey::COUNT){site_index_=0;if(++site_round_==site_survey::ROUNDS){site_end("complete");return;}}
 }
}
}
