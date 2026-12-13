#pragma once
#include "esphome/core/component.h"
#include <cstddef>
#include <vector>
namespace esphome::sx126x {
enum SX126xBw : uint8_t {SX126X_BW_7810,SX126X_BW_10420,SX126X_BW_15630,SX126X_BW_20830,SX126X_BW_31250,SX126X_BW_41670,SX126X_BW_62500,SX126X_BW_125000,SX126X_BW_250000,SX126X_BW_500000};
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
 SX126xBw bw=SX126X_BW_125000;uint8_t sf=7,cr=1;uint16_t preamble=8;
 void set_bandwidth(SX126xBw x){bw=x;}
 void set_spreading_factor(uint8_t x){sf=x;}
 void set_coding_rate(uint8_t x){cr=x;}
 void set_preamble_size(uint16_t x){preamble=x;}

 unsigned configurations=0;void configure(){++configurations;scanning=false;packet_type=1;site_sync=0x1424;site_irq=0;}
 std::vector<std::vector<uint8_t>> spi_frames;std::vector<uint8_t> spi_frame;
 uint8_t packet_type=1, survey_raw=200;
 bool scanning=false,bad_survey_sample=false,bad_restore_sample=false,bad_site_irq=false;
 uint16_t site_irq=0,site_sync=0x1424;uint8_t site_packet_rssi=170;
 std::vector<uint8_t> site_payload;uint8_t site_offset=250;bool bad_site_buffer=false;
 void enable(){spi_frame.clear();}
 uint8_t transfer_byte(uint8_t v){spi_frame.push_back(v);if(spi_frame.front()==0x1d){if(spi_frame.size()==4)return 0x34;if(spi_frame.size()==5)return uint8_t(site_sync>>8);if(spi_frame.size()==6)return uint8_t(site_sync);}
 if(spi_frame.front()==0x12){if(spi_frame.size()==2)return bad_site_irq?0xff:0x54;if(spi_frame.size()==3)return uint8_t(site_irq>>8);if(spi_frame.size()==4)return uint8_t(site_irq);}
 if(spi_frame.front()==0x13){if(spi_frame.size()==2)return 0x54;if(spi_frame.size()==3)return uint8_t(site_payload.size());if(spi_frame.size()==4)return site_offset;}
 if(spi_frame.front()==0x1e){if(spi_frame.size()==3)return bad_site_buffer?0xff:0x54;if(spi_frame.size()>3){const auto i=uint8_t(spi_frame[1]-site_offset+spi_frame.size()-4);return i<site_payload.size()?site_payload[i]:0;}}
 if(spi_frame.front()==0x14){if(spi_frame.size()==2)return 0x54;if(spi_frame.size()==3)return site_packet_rssi;}
 if(spi_frame.front()==0x11){if(spi_frame.size()==2)return 0x24;if(spi_frame.size()==3)return packet_type;}if(spi_frame.front()==0x15){if(spi_frame.size()==2)return (scanning?bad_survey_sample:bad_restore_sample)?0xff:0x54;if(spi_frame.size()==3)return survey_raw;}return 0;}
 void disable(){if(spi_frame[0]==0x0d&&spi_frame.size()==5)site_sync=uint16_t(uint16_t(spi_frame[3])<<8|spi_frame[4]);if(spi_frame[0]==0x02)site_irq&=~uint16_t(uint16_t(spi_frame[1])<<8|spi_frame[2]);if(spi_frame[0]==0x8b)scanning=true;if(spi_frame[0]==0x8a)packet_type=spi_frame[1];spi_frames.push_back(spi_frame);}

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
