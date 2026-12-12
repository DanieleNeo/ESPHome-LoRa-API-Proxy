#pragma once
#include <cstdint>
#include <vector>
namespace esphome::spi {
enum {BIT_ORDER_MSB_FIRST,CLOCK_POLARITY_LOW,CLOCK_PHASE_LEADING,DATA_RATE_2MHZ};
extern std::vector<std::vector<uint8_t>> frames;extern uint8_t fake_status,fake_rssi;
template<int,int,int,int> class SPIDevice {std::vector<uint8_t> current;public:void spi_setup(){}void enable(){current.clear();}void disable(){frames.push_back(current);}uint8_t transfer_byte(uint8_t v){current.push_back(v);if(current[0]==0x15){if(current.size()==2)return fake_status;if(current.size()==3)return fake_rssi;}return 0;}};
}
