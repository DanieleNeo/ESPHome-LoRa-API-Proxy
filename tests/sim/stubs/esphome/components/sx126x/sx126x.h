#pragma once
#include "esphome/core/component.h"
#include <cstddef>
namespace esphome::sx126x {
enum class SX126xError {NONE};
// The simulator routes transmitted packets to the other radio after calculated airtime.
class SX126x: public Component {public:
 void set_rx_start(bool v){rx=v;}
 void set_pa_power(int8_t p){power=p;}
 void configure(){}
 SX126xError transmit_packet(const uint8_t*,size_t);
 bool rx=true;int8_t power=10;
};
}
