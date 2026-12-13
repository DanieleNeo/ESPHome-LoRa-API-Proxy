#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
#include <cmath>
#include <vector>
#include <algorithm>
namespace esphome::lora_api_wire {
// Fixed channel plan from RC1. RC4 validates bandwidth against subband edges;
// the shared rolling-hour budget remains conservative across all channels.
constexpr uint32_t BOOTSTRAP_KHZ=868300;
constexpr std::array<uint32_t,10> OPERATING_CHANNELS={868100,868150,868200,868250,868300,868350,868400,868450,868500,869525};
inline bool operating_channel(uint32_t f){for(auto c:OPERATING_CHANNELS)if(c==f)return true;return false;}
constexpr uint16_t ALL_CHANNELS=(1u<<OPERATING_CHANNELS.size())-1u;
constexpr uint16_t BOOTSTRAP_ONLY=1u<<4;
// The legacy mask remains the default. Laboratory centres are an explicit local list.
inline bool lab_center(uint32_t f){return f>=863075&&f<=869925&&(f-863000)%25==0;}
struct ChannelPlan {
 uint16_t legacy; std::vector<uint32_t> lab;
 ChannelPlan(uint16_t m=ALL_CHANNELS):legacy(m){}
 void add_lab(uint32_t f){if(lab_center(f)&&std::find(lab.begin(),lab.end(),f)==lab.end()){lab.push_back(f);std::sort(lab.begin(),lab.end());}}
};
inline bool channel_allowed(uint32_t f,const ChannelPlan &p){if(!p.lab.empty())return std::find(p.lab.begin(),p.lab.end(),f)!=p.lab.end();for(size_t i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==f)return (p.legacy&(1u<<i))!=0;return false;}
inline std::vector<uint32_t> plan_channels(const ChannelPlan &p){if(!p.lab.empty())return p.lab;std::vector<uint32_t> v;for(auto f:OPERATING_CHANNELS)if(channel_allowed(f,p))v.push_back(f);return v;}
inline uint32_t next_scan_channel(uint32_t f,const ChannelPlan &p){auto v=plan_channels(p);if(v.empty())return 0;auto i=std::find(v.begin(),v.end(),f);return i==v.end()||++i==v.end()?v.front():*i;}
// Shared PHY, independent of each transmitter's local power. Restrict the
// qualification to frames comfortably below the legacy 4 s TX limit.
constexpr std::array<float,10> LORA_BW_KHZ={7.81f,10.42f,15.63f,20.83f,31.25f,41.67f,62.5f,125.f,250.f,500.f};
inline int bw_index(float bw){for(unsigned i=0;i<LORA_BW_KHZ.size();++i)if(std::isfinite(bw)&&std::abs(bw-LORA_BW_KHZ[i])<0.005f)return int(i);return -1;}
struct Phy;
inline uint32_t phy_airtime_ms(size_t length,const Phy &p);
struct Phy {
 uint32_t khz=BOOTSTRAP_KHZ; float bw=125; uint8_t sf=7,cr=5,preamble=8;
 bool operator==(const Phy &o)const{return khz==o.khz&&bw==o.bw&&sf==o.sf&&cr==o.cr&&preamble==o.preamble;}
 bool operator!=(const Phy &o)const{return !(*this==o);}
 bool fixed_modulation()const{return bw==125&&sf==7&&cr==5&&preamble==8;}
 bool valid(const ChannelPlan &plan=ALL_CHANNELS)const{
  if(!channel_allowed(khz,plan)||bw_index(bw)<0||LORA_BW_KHZ[bw_index(bw)]!=bw||sf<6||sf>12||cr<5||cr>8||preamble<(sf==6?12:8)||preamble>32)return false;
  if(phy_airtime_ms(194,*this)>3500)return false;
  const uint32_t lo=!plan.lab.empty()?863000:khz==869525?869400:868000,hi=!plan.lab.empty()?870000:khz==869525?869650:868600;
  const uint32_t width=uint32_t(std::lround(bw*1000));
  return 2000u*khz>2000u*lo+width&&2000u*khz<2000u*hi-width;
 }
 // Structural validity alone is NEVER a local admission decision.
 bool wire_valid()const{if(valid())return true;ChannelPlan p(0);p.add_lab(khz);return !p.lab.empty()&&valid(p);}
 bool legacy_shape()const{return (bw==125||bw==250)&&sf>=7&&sf<=9;}


};
// A small, configurable set of modulation presets keeps cold SCAN bounded.
// Entries must match SCAN_MODULATIONS in policy_rules.py (tested on host).
constexpr std::array<Phy,4> SCAN_PRESETS={Phy{},Phy{BOOTSTRAP_KHZ,125,8,5,8},Phy{BOOTSTRAP_KHZ,125,9,5,8},Phy{BOOTSTRAP_KHZ,250,9,6,12}};
constexpr uint8_t ALL_SCAN_PRESETS=(1u<<SCAN_PRESETS.size())-1u;
inline bool scan_phy_allowed(const Phy &p,const ChannelPlan &channels,uint8_t presets){
 if(!p.valid(channels))return false;
 for(size_t i=0;i<SCAN_PRESETS.size();++i){auto q=SCAN_PRESETS[i];q.khz=p.khz;if((presets&(1u<<i))&&p==q)return true;}
 return false;
}
inline Phy next_scan_phy(const Phy &current,const ChannelPlan &channels,uint8_t presets){
 const auto list=plan_channels(channels);const size_t n=list.size(),total=n*SCAN_PRESETS.size();if(!n)return Phy{0};
 size_t start=total-1;
 for(size_t i=0;i<total;++i){auto p=SCAN_PRESETS[i/n];p.khz=list[i%n];if(p==current){start=i;break;}}
 for(size_t i=1;i<=total;++i){size_t j=(start+i)%total;auto p=SCAN_PRESETS[j/n];p.khz=list[j%n];if(scan_phy_allowed(p,channels,presets))return p;}
 return Phy{0};
}
// Compact canonical PHY code. All fields are authenticated by the control frame.
// Preserve all legacy codes. Extended codes use marker bit 18 and an 18-bit mixed-radix index.
constexpr uint32_t EXT_PHY=1u<<18, WIDE_PHY=1u<<21;
inline uint32_t phy_code(const Phy &p){
 if(!p.wire_valid())return 0;
 if(p.legacy_shape()){
  if(p.valid()){for(unsigned i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==p.khz)return 0x4000u|i|(uint32_t(p.bw==250)<<4)|(uint32_t(p.sf-7)<<5)|(uint32_t(p.cr-5)<<7)|(uint32_t(p.preamble-8)<<9);}
  return EXT_PHY|((((((p.khz-863000)/25)*2+uint32_t(p.bw==250))*3+(p.sf-7))*4+(p.cr-5))*25+(p.preamble-8));
 }
 return WIDE_PHY|((((((p.khz-863000)/25)*10+unsigned(bw_index(p.bw)))*7+(p.sf-6))*4+(p.cr-5))*25+(p.preamble-8));
}
inline bool decode_phy(uint32_t v,Phy &p){
 Phy x;
 if((v&WIDE_PHY)&&!(v&~(2*WIDE_PHY-1))){uint32_t n=v&(WIDE_PHY-1);x.preamble=8+n%25;n/=25;x.cr=5+n%4;n/=4;x.sf=6+n%7;n/=7;x.bw=LORA_BW_KHZ[n%10];n/=10;if(n>280)return false;x.khz=863000+n*25;}
 else if((v&EXT_PHY)&&!(v&~(2*EXT_PHY-1))){uint32_t n=v&(EXT_PHY-1);x.preamble=8+n%25;n/=25;x.cr=5+n%4;n/=4;x.sf=7+n%3;n/=3;x.bw=n%2?250:125;n/=2;if(n>280)return false;x.khz=863000+n*25;}
 else {if(!(v&0x4000u)||(v&~0x7fffu)||(v&15)>=OPERATING_CHANNELS.size())return false;x=Phy{OPERATING_CHANNELS[v&15],v&16?250.f:125.f,uint8_t(7+((v>>5)&3)),uint8_t(5+((v>>7)&3)),uint8_t(8+((v>>9)&31))};}
 if(!x.wire_valid()||phy_code(x)!=v)return false;
 p=x;return true;
}
inline uint32_t phy_airtime_ms(size_t length,const Phy &p={}){
 const double symbol=double(1u<<p.sf)/p.bw;
 const int de=symbol>16.38?1:0; // Matches driver LDRO threshold.
 // SF6 has a longer frame overhead; conservatively retain the SF7 numerator.
 const double n=std::ceil(double(int(8*length)-4*p.sf+28+16)/(4*(p.sf-2*de)));
 return uint32_t(std::ceil((p.preamble+(p.sf==6?6.25:4.25)+8+p.cr*(n>0?n:0))*symbol))+10;
}
constexpr uint32_t MIGRATION_TRIAL_MS=30000;
inline bool deadline_reached(uint32_t now,uint32_t deadline){return int32_t(now-deadline)>=0;}
}
