#pragma once
#include "esphome/core/component.h"
#include "esphome/core/gpio.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/button/button.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "survey_core.h"
#include <initializer_list>
namespace esphome::lora_survey {
// Independent receive-only hardware owner. Never instantiate alongside sx126x.
class LoraSurvey : public Component, public spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST,spi::CLOCK_POLARITY_LOW,spi::CLOCK_PHASE_LEADING,spi::DATA_RATE_2MHZ> {
 public:
  void set_pins(GPIOPin *rst,GPIOPin *busy){rst_=rst;busy_=busy;}
  void set_radio_options(int tcxo,bool rf_switch,bool dcdc){tcxo_=tcxo;rf_switch_=rf_switch;dcdc_=dcdc;}
  void set_plan(uint32_t first,uint32_t last,uint32_t step,uint8_t bw,unsigned samples,uint32_t settle,uint32_t spacing,uint32_t pause,uint8_t threshold){first_=first;last_=last;step_=step;bw_=bw;samples_=samples;settle_=settle;spacing_=spacing;pause_=pause;threshold_=threshold;}
  void set_status(text_sensor::TextSensor *s){status_=s;}
  void set_chunk(unsigned i,text_sensor::TextSensor *s){if(i<chunks_.size())chunks_[i]=s;}
  void start();void stop();
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::LATE;}
 protected:
  bool wait_ready();bool write(std::initializer_list<uint8_t> bytes);bool tune(uint32_t khz);bool sample(uint8_t &raw);void fault(const char *reason);
  void publish(const char *s){if(status_)status_->publish_state(s);}
  GPIOPin *rst_=nullptr,*busy_=nullptr;
  std::array<text_sensor::TextSensor*,CHUNKS> chunks_{};text_sensor::TextSensor *status_=nullptr;
  int tcxo_=1;bool rf_switch_=true,dcdc_=false,running_=false,tuned_=false;
  uint32_t first_=863000,last_=870000,step_=50,frequency_=863000,settle_=15,spacing_=10,pause_=1000,due_=0,seq_=0,boot_=0;
  uint8_t bw_=3,threshold_=190;unsigned samples_=8;
  std::vector<uint8_t> readings_;std::vector<Bin> bins_;
};
class SurveyButton : public button::Button {
 public:SurveyButton(LoraSurvey *p,bool start):parent_(p),start_(start){}
 protected:void press_action() override{if(start_)parent_->start();else parent_->stop();}
 private:LoraSurvey *parent_;bool start_;
};
}
