#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace esphome::lora_survey {
// Values are expressed in the SX126x unsigned half-dB attenuation units.
// Occupancy is the fraction of samples above the user's absolute RSSI threshold.
struct Bin {uint8_t mean=0,peak=0,floor=0,occupancy=0;};
constexpr unsigned CHUNK_BINS=24,CHUNKS=6,MAX_BINS=CHUNK_BINS*CHUNKS;
inline bool valid_plan(uint32_t first,uint32_t last,uint32_t step){return first>=863000&&last<=870000&&first<=last&&step>=25&&step<=500&&(last-first)%step==0&&(last-first)/step+1<=MAX_BINS;}
inline uint32_t pll_word(uint32_t khz){return uint32_t((uint64_t(khz)*1000*(1ull<<25)+16000000)/32000000);}
inline Bin summarize(std::vector<uint8_t> v,uint8_t threshold){
 if(v.empty())return {};
 double power=0;unsigned busy=0;for(auto x:v){power+=std::pow(10.0,-double(x)/20.0);busy+=x<=threshold;}
 std::sort(v.begin(),v.end());
 auto mean=std::lround(-20*std::log10(power/v.size()));
 return {uint8_t(std::clamp<long>(mean,0,255)),v.front(),v[(v.size()-1)*9/10],uint8_t((100*busy+v.size()/2)/v.size())};
}
inline std::string encode_chunk(uint32_t boot,uint32_t seq,uint32_t first,uint32_t step,const std::vector<Bin>& bins,unsigned chunk){
 const size_t from=std::min<size_t>(chunk*CHUNK_BINS,bins.size()), count=std::min<size_t>(CHUNK_BINS,bins.size()-from);
 std::string s=std::to_string(boot)+":"+std::to_string(seq)+":"+std::to_string(first+from*step)+":"+std::to_string(step)+":"+std::to_string(count)+":";
 const char *hex="0123456789abcdef";
 for(size_t i=from;i<from+count;++i)for(auto x:{bins[i].mean,bins[i].peak,bins[i].floor,bins[i].occupancy}){s+=hex[x>>4];s+=hex[x&15];}
 return s;
}
}
