#pragma once
#include "esphome/core/component.h"
#include <cstddef>
namespace esphome::sx126x {
#if __has_include("esphome/components/sx126x/sx126x_radio.h")
enum class SX126xError {SX126X_ERROR_NONE, SX126X_ERROR_BUSY, SX126X_ERROR_TIMEOUT};
class SX126xTransmitListener {public: virtual void on_transmit_complete(SX126xError)=0;};
#else
enum class SX126xError {NONE};
#endif
// The simulator routes transmitted packets to the other radio after calculated airtime.
class SX126x: public Component {public:
 void set_rx_start(bool v){rx=v;}
 void set_pa_power(int8_t p){power=p;}
 void set_frequency(uint32_t f){frequency=f;}
 uint32_t frequency=868300000;
 unsigned configurations=0;void configure(){++configurations;}
 SX126xError transmit_packet(const uint8_t*,size_t);
#if __has_include("esphome/components/sx126x/sx126x_radio.h")
 SX126xError start_transmit_async(SX126xTransmitListener*,const uint8_t*,size_t,uint32_t=4000);
 bool is_transmitting()const{return listener!=nullptr;}
 bool is_receiving()const{return receiving;}
 SX126xTransmitListener *listener=nullptr;
 bool receiving=false,reject_once=false,fail_once=false;
#endif
 bool rx=true;int8_t power=10;
};
}
