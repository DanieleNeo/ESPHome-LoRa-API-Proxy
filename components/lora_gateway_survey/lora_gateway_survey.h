#pragma once
#include "esphome/core/component.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/lora_api_gateway/lora_api_gateway.h"
#include "survey_core.h"
#include "esphome/core/helpers.h"
#include "rf_bench.h"
#include "fast_survey.h"
#include "site_survey.h"
#include "esphome/components/number/number.h"
#include "esphome/components/select/select.h"
#include <initializer_list>
namespace esphome::lora_gateway_survey {
class GatewaySurvey : public Component {
 public:
  void set_gateway(lora_api_gateway::LoraApiGateway *g){gateway_=g;}
  void set_busy_gpio(int pin){busy_gpio_=pin;}
  void set_dio1_gpio(int pin){dio1_gpio_=pin;}
  void set_plan(uint32_t first,uint32_t last,uint32_t step,uint8_t bw,unsigned samples,uint32_t settle,uint32_t spacing,uint32_t pause,uint8_t threshold){first_=first;last_=last;step_=step;bw_=bw;samples_=samples;settle_=settle;spacing_=spacing;pause_=pause;threshold_=threshold;}
  void set_monitor_timeout(uint32_t seconds){timeout_ms_=seconds*1000u;}
  void set_profile(unsigned p){profile_=p;}
  void set_publish_fps(unsigned fps){fps_=fps;}
  void set_gfsk_bw(unsigned b){bandwidth_=b;}
  void set_number(unsigned i,number::Number *n){if(i<controls_.size())controls_[i]=n;}
  void set_profile_select(select::Select *s){profile_select_=s;}
  void set_bw_select(select::Select *s){bw_select_=s;}
  void set_hold_chunk(unsigned i,text_sensor::TextSensor *s){if(i<hold_chunks_.size())hold_chunks_[i]=s;}
  void set_performance(text_sensor::TextSensor *s){performance_=s;}
  void control(unsigned index,float value);void choose_profile(size_t index);void choose_bw(size_t index);
  void publish_controls();
  void set_status(text_sensor::TextSensor *s){status_=s;}
  void set_chunk(unsigned i,text_sensor::TextSensor *s){if(i<chunks_.size())chunks_[i]=s;}
  void start(bool single);void stop();void start_benchmark();void start_site();
  void set_site_profile(unsigned i,const char *name,uint32_t khz,uint32_t bw_hz,uint8_t bw,uint8_t sf,uint8_t cr,uint8_t preamble,uint16_t sync,uint8_t family){
   if(i>0&&i<site_custom_.size())site_custom_[i]={name,khz,bw_hz,bw,sf,cr,preamble,sync,static_cast<site_survey::Family>(family)};
  }
  void set_site_dwell(unsigned seconds){site_dwell_ms_=seconds*1000u;}
  void set_site_result(unsigned i,text_sensor::TextSensor *s){if(i<site_results_.size())site_results_[i]=s;}
  void set_site_summary(text_sensor::TextSensor *s){site_summary_=s;}
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::LATE;}
 protected:
  void site_loop();void site_end(const char *reason);bool site_tune();bool site_poll();void site_publish();
  bool site_read(uint8_t opcode,uint8_t *data,unsigned len);
  bool site_sync(uint16_t &sync);
  bool site_buffer(uint8_t offset,uint8_t *data,unsigned len);
  bool site_classify(site_survey::Result &result);
  bool site_active_=false,site_listening_=false;
  uint32_t site_dwell_ms_=15000,site_visit_start_=0,site_poll_due_=0;
  bool site_restore_pending_=false;std::string site_end_reason_;
  unsigned site_index_=0,site_round_=0;
  std::array<site_survey::Profile,site_survey::COUNT> site_profiles_{},site_custom_{};
  std::array<site_survey::Result,site_survey::COUNT> site_stats_{};
  std::array<text_sensor::TextSensor*,site_survey::COUNT> site_results_{};
  text_sensor::TextSensor *site_summary_=nullptr;
  bool ready();bool write(std::initializer_list<uint8_t> bytes);bool sample(uint8_t &raw);bool tune_bin();bool acquire();bool release();void fail(const char *reason);
  bool configure_monitor();bool monitor_step();void publish_frame();void publish_performance();
  void bench_loop();bool bench_setup_case();bool bench_step();void bench_report();void bench_report_step();void bench_end(const char *reason);
  bool bench_packet_type(uint8_t expected);
  bool bench_active_=false,bench_configured_=false,bench_tuned_=false,bench_reporting_=false,bench_verify_restore_=false;
  unsigned bench_case_=0,bench_repeat_=0,bench_report_index_=0;
  int64_t bench_elapsed_=0,bench_report_started_=0;
  uint32_t bench_report_due_=0;
  int64_t bench_due_=0,bench_started_=0,bench_last_exit_=0,bench_bin_started_=0;
  uint32_t bench_frequency_=863000;
  rf_bench::Metrics bench_metrics_{};
  std::vector<uint8_t> bench_readings_;std::vector<lora_survey::Bin> bench_bins_;
  HighFrequencyLoopRequester bench_fast_loop_,monitor_fast_loop_;
  bool monitor_configured_=false;unsigned profile_=2,bandwidth_=1,fps_=2;
  unsigned monitor_samples_=8;uint32_t monitor_settle_=1000,monitor_spacing_=200;
  int64_t monitor_due_=0,sweep_started_=0,last_frame_us_=0;
  uint32_t last_publish_=0,perf_due_=0,acquired_=0,published_=0,last_published_acquired_=0;
  std::vector<uint8_t> hold_;std::vector<lora_survey::Bin> latest_;
  std::array<text_sensor::TextSensor*,2> hold_chunks_{};
  std::array<number::Number*,6> controls_{};
  select::Select *profile_select_=nullptr,*bw_select_=nullptr;
  text_sensor::TextSensor *performance_=nullptr;
  void publish(const char *s){if(status_)status_->publish_state(s);}
  lora_api_gateway::LoraApiGateway *gateway_=nullptr;
  int busy_gpio_=-1,dio1_gpio_=-1;bool running_=false,single_=false,tuned_=false,restore_pending_=false;
  uint32_t first_=863000,last_=870000,step_=50,frequency_=863000,settle_=15,spacing_=10,pause_=1000,due_=0,started_=0,progress_due_=0,timeout_ms_=300000,seq_=0,boot_=0;
  uint8_t bw_=3,threshold_=190;unsigned samples_=8;
  std::array<text_sensor::TextSensor*,lora_survey::CHUNKS> chunks_{};text_sensor::TextSensor *status_=nullptr;
  std::vector<uint8_t> readings_;std::vector<lora_survey::Bin> bins_;
};
class SurveyNumber final:public number::Number {
 public:SurveyNumber(GatewaySurvey *p,unsigned i):parent_(p),index_(i){}
 protected:void control(float value) override{parent_->control(index_,value);}
 private:GatewaySurvey *parent_;unsigned index_;
};
class SurveySelect final:public select::Select {
 public:SurveySelect(GatewaySurvey *p,unsigned i):parent_(p),index_(i){}
 protected:void control(size_t value) override{if(index_==0)parent_->choose_profile(value);else parent_->choose_bw(value);}
 private:GatewaySurvey *parent_;unsigned index_;
};
class SurveyButton:public button::Button {
 public:SurveyButton(GatewaySurvey *p,int mode):parent_(p),mode_(mode){}
 protected:void press_action() override{if(mode_==0)parent_->stop();else if(mode_==3)parent_->start_benchmark();else if(mode_==4)parent_->start_site();else parent_->start(mode_==2);}
 private:GatewaySurvey *parent_;int mode_;
};
}
