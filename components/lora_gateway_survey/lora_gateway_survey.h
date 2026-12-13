#pragma once
#include "esphome/core/component.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/lora_api_gateway/lora_api_gateway.h"
#include "survey_core.h"
#include "esphome/core/helpers.h"
#include "rf_bench.h"
#include <initializer_list>
namespace esphome::lora_gateway_survey {
class GatewaySurvey : public Component {
 public:
  void set_gateway(lora_api_gateway::LoraApiGateway *g){gateway_=g;}
  void set_busy_gpio(int pin){busy_gpio_=pin;}
  void set_dio1_gpio(int pin){dio1_gpio_=pin;}
  void set_plan(uint32_t first,uint32_t last,uint32_t step,uint8_t bw,unsigned samples,uint32_t settle,uint32_t spacing,uint32_t pause,uint8_t threshold){first_=first;last_=last;step_=step;bw_=bw;samples_=samples;settle_=settle;spacing_=spacing;pause_=pause;threshold_=threshold;}
  void set_monitor_timeout(uint32_t seconds){timeout_ms_=seconds*1000u;}
  void set_status(text_sensor::TextSensor *s){status_=s;}
  void set_chunk(unsigned i,text_sensor::TextSensor *s){if(i<chunks_.size())chunks_[i]=s;}
  void start(bool single);void stop();void start_benchmark();
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::LATE;}
 protected:
  bool ready();bool write(std::initializer_list<uint8_t> bytes);bool sample(uint8_t &raw);bool tune_bin();bool acquire();bool release();void fail(const char *reason);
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
  HighFrequencyLoopRequester bench_fast_loop_;
  void publish(const char *s){if(status_)status_->publish_state(s);}
  lora_api_gateway::LoraApiGateway *gateway_=nullptr;
  int busy_gpio_=-1,dio1_gpio_=-1;bool running_=false,single_=false,tuned_=false,restore_pending_=false;
  uint32_t first_=863000,last_=870000,step_=50,frequency_=863000,settle_=15,spacing_=10,pause_=1000,due_=0,started_=0,progress_due_=0,timeout_ms_=300000,seq_=0,boot_=0;
  uint8_t bw_=3,threshold_=190;unsigned samples_=8;
  std::array<text_sensor::TextSensor*,lora_survey::CHUNKS> chunks_{};text_sensor::TextSensor *status_=nullptr;
  std::vector<uint8_t> readings_;std::vector<lora_survey::Bin> bins_;
};
class SurveyButton:public button::Button {
 public:SurveyButton(GatewaySurvey *p,int mode):parent_(p),mode_(mode){}
 protected:void press_action() override{if(mode_==0)parent_->stop();else if(mode_==3)parent_->start_benchmark();else parent_->start(mode_==2);}
 private:GatewaySurvey *parent_;int mode_;
};
}
