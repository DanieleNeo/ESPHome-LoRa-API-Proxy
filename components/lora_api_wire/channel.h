#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
#include <cmath>
namespace esphome::lora_api_wire {
// Fixed channel plan from RC1. RC4 validates bandwidth against subband edges;
// the shared rolling-hour budget remains conservative across all channels.
constexpr uint32_t BOOTSTRAP_KHZ=868300;
constexpr std::array<uint32_t,10> OPERATING_CHANNELS={868100,868150,868200,868250,868300,868350,868400,868450,868500,869525};
inline bool operating_channel(uint32_t f){for(auto c:OPERATING_CHANNELS)if(c==f)return true;return false;}
constexpr uint16_t ALL_CHANNELS=(1u<<OPERATING_CHANNELS.size())-1u;
constexpr uint16_t BOOTSTRAP_ONLY=1u<<4;
inline bool channel_allowed(uint32_t f,uint16_t mask){for(size_t i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==f)return (mask&(1u<<i))!=0;return false;}
inline uint32_t next_scan_channel(uint32_t f,uint16_t mask){
 size_t start=0;for(size_t i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==f){start=i;break;}
 for(size_t n=1;n<=OPERATING_CHANNELS.size();++n){auto c=OPERATING_CHANNELS[(start+n)%OPERATING_CHANNELS.size()];if(channel_allowed(c,mask))return c;}
 return 0;
}
// Shared PHY, independent of each transmitter's local power. Restrict the
// initial qualification to frames comfortably below the legacy 4 s TX limit.
struct Phy {
 uint32_t khz=BOOTSTRAP_KHZ; uint16_t bw=125; uint8_t sf=7,cr=5,preamble=8;
 bool operator==(const Phy &o)const{return khz==o.khz&&bw==o.bw&&sf==o.sf&&cr==o.cr&&preamble==o.preamble;}
 bool operator!=(const Phy &o)const{return !(*this==o);}
 bool fixed_modulation()const{return bw==125&&sf==7&&cr==5&&preamble==8;}
 bool valid(uint16_t mask=ALL_CHANNELS)const{
  if(!channel_allowed(khz,mask)||(bw!=125&&bw!=250)||sf<7||sf>9||cr<5||cr>8||preamble<8||preamble>32)return false;
  // Nominal occupied width must fit inside the qualified subband, with guard.
  const uint32_t lo=khz==869525?869400:868000,hi=khz==869525?869650:868600;
  return 2*khz>2*lo+bw&&2*khz<2*hi-bw;
 }
};
// A small, configurable set of modulation presets keeps cold SCAN bounded.
// Entries must match SCAN_MODULATIONS in policy_rules.py (tested on host).
constexpr std::array<Phy,4> SCAN_PRESETS={Phy{},Phy{BOOTSTRAP_KHZ,125,8,5,8},Phy{BOOTSTRAP_KHZ,125,9,5,8},Phy{BOOTSTRAP_KHZ,250,9,6,12}};
constexpr uint8_t ALL_SCAN_PRESETS=(1u<<SCAN_PRESETS.size())-1u;
inline bool scan_phy_allowed(const Phy &p,uint16_t channels,uint8_t presets){
 if(!p.valid(channels))return false;
 for(size_t i=0;i<SCAN_PRESETS.size();++i){auto q=SCAN_PRESETS[i];q.khz=p.khz;if((presets&(1u<<i))&&p==q)return true;}
 return false;
}
inline Phy next_scan_phy(const Phy &current,uint16_t channels,uint8_t presets){
 constexpr size_t n=OPERATING_CHANNELS.size(),total=n*SCAN_PRESETS.size();
 size_t start=total-1;
 for(size_t i=0;i<total;++i){auto p=SCAN_PRESETS[i/n];p.khz=OPERATING_CHANNELS[i%n];if(p==current){start=i;break;}}
 for(size_t i=1;i<=total;++i){size_t j=(start+i)%total;auto p=SCAN_PRESETS[j/n];p.khz=OPERATING_CHANNELS[j%n];if(scan_phy_allowed(p,channels,presets))return p;}
 return Phy{0};
}
// Compact canonical PHY code. All fields are authenticated by the control frame.
inline uint32_t phy_code(const Phy &p){if(!p.valid())return 0;for(unsigned i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==p.khz)return 0x4000u|i|(uint32_t(p.bw==250)<<4)|(uint32_t(p.sf-7)<<5)|(uint32_t(p.cr-5)<<7)|(uint32_t(p.preamble-8)<<9);return 0;}
inline bool decode_phy(uint32_t v,Phy &p){if(!(v&0x4000u)||(v&~0x7fffu)||(v&15)>=OPERATING_CHANNELS.size())return false;Phy x{OPERATING_CHANNELS[v&15],uint16_t(v&16?250:125),uint8_t(7+((v>>5)&3)),uint8_t(5+((v>>7)&3)),uint8_t(8+((v>>9)&31))};if(!x.valid()||phy_code(x)!=v)return false;p=x;return true;}
inline uint32_t phy_airtime_ms(size_t length,const Phy &p={}){
 const double symbol=double(1u<<p.sf)/p.bw;
 const int de=symbol>16.38?1:0; // Matches driver LDRO threshold.
 const double n=std::ceil(double(int(8*length)-4*p.sf+28+16)/(4*(p.sf-2*de)));
 return uint32_t(std::ceil((p.preamble+4.25+8+p.cr*(n>0?n:0))*symbol))+10;
}
constexpr uint32_t MIGRATION_TRIAL_MS=30000;
inline bool deadline_reached(uint32_t now,uint32_t deadline){return int32_t(now-deadline)>=0;}
}
