#include "../components/lora_survey/lora_survey.h"
#include <cassert>
#include <iostream>
using namespace esphome;
namespace esphome {uint32_t time_ms=0;uint32_t millis(){return time_ms;}void delay(uint32_t t){time_ms+=t;}void delayMicroseconds(uint32_t){}}
namespace esphome::spi {std::vector<std::vector<uint8_t>> frames;uint8_t fake_status=0x54,fake_rssi=200;}
void mock_log(const char*,const char*,...){}
struct Probe:lora_survey::LoraSurvey{bool try_tx(){return write({0x83,0,0,0});}};
int main(){
 GPIOPin reset,busy;Probe p;text_sensor::TextSensor status;std::array<text_sensor::TextSensor,6> chunks;
 p.set_pins(&reset,&busy);p.set_status(&status);for(unsigned i=0;i<6;++i)p.set_chunk(i,&chunks[i]);
 p.set_plan(868250,868350,50,3,4,10,5,1000,190);p.setup();assert(!p.is_failed()&&reset.value&&status.published=="Idle - receive only");
 assert(!p.try_tx());const auto idle=spi::frames.size();for(int i=0;i<100;++i){++time_ms;p.loop();}assert(spi::frames.size()==idle);
 p.start();for(int i=0;i<500;++i){++time_ms;p.loop();}
 assert(!p.is_failed()&&chunks[0].published=="1234:1:868250:50:3:c8c8c800c8c8c800c8c8c800");
 assert(chunks[5].published=="1234:1:868400:50:0:");unsigned tunes=0,samples=0;for(auto &f:spi::frames){assert(f[0]!=0x83&&f[0]!=0xd1&&f[0]!=0xd2);tunes+=f[0]==0x86;samples+=f[0]==0x15;}assert(tunes==3&&samples==12);
 p.stop();assert(status.published=="Idle - receive only");p.start();spi::fake_status=0xff;for(int i=0;i<50;++i){++time_ms;p.loop();}assert(p.is_failed()&&!reset.value);
 Probe stuck;GPIOPin rst2,busy2;busy2.value=true;stuck.set_pins(&rst2,&busy2);stuck.setup();assert(stuck.is_failed()&&!rst2.value);
 std::cout<<"PASS: simulated SPI RX-only scanner, exact sweep/chunks, start/stop, forbidden TX opcode, invalid RSSI status and BUSY timeout\n";
}
