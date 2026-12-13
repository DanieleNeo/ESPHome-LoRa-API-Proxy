#include "../components/lora_survey/survey_core.h"
#include <cassert>
#include "../components/lora_gateway_survey/fast_survey.h"
#include "../components/lora_gateway_survey/site_classifier.h"
#include <random>
#include <iostream>
using namespace esphome::lora_survey;
int main(){
 assert(valid_plan(863000,870000,50));assert(!valid_plan(863000,870000,25));assert(!valid_plan(862000,870000,50));assert(!valid_plan(863000,870000,55));
 assert(pll_word(868300)==uint32_t(std::lround(868300000.0*33554432.0/32000000.0)));
 auto b=summarize({200,200,200,200},190);assert(b.mean==200&&b.peak==200&&b.floor==200&&b.occupancy==0);
 b=summarize({200,200,160,200},190);assert(b.mean<180&&b.peak==160&&b.floor==200&&b.occupancy==25);
 std::vector<Bin> bins(141,b);auto c=encode_chunk(4294967295u,4294967295u,863000,50,bins,0);assert(c.size()<255&&c.find(":24:")!=std::string::npos);assert(encode_chunk(1,1,863000,50,bins,5).find(":21:")!=std::string::npos);
 assert(encode_chunk(1,1,863000,50,std::vector<Bin>(1,b),5).find(":0:")!=std::string::npos);
 std::mt19937 rng(12345);namespace fast=esphome::lora_gateway_survey::fast_survey;
 for(unsigned i=0;i<10000;++i){std::vector<uint8_t> v(1+rng()%64);for(auto &x:v)x=uint8_t(rng()%256);auto a=summarize(v,190),f=fast::summarize(v,190);assert(std::abs(int(a.mean)-int(f.mean))<=1&&a.peak==f.peak&&a.floor==f.floor&&a.occupancy==f.occupancy);}
 for(unsigned x=0;x<256;++x)assert(fast::summarize({uint8_t(x)},190).mean==x);
 assert(fast::encode_hold(4294967295u,4294967295u,863000,50,std::vector<uint8_t>(141,200),0).size()<255);
 assert(fast::encode_hold(1,1,863000,50,std::vector<uint8_t>(141,200),1).find(":69:")!=std::string::npos);
 namespace site=esphome::lora_gateway_survey::site_survey;
 std::array<uint8_t,18> h{};h[0]=0x4c;h[1]=4;h[8]=h[12]=h[17]=1;
 assert(site::proxy_header(h.data(),18,35));assert(!site::proxy_header(h.data(),17,35));assert(!site::proxy_header(h.data(),18,34));assert(!site::proxy_header(h.data(),18,195));
 h[17]=2;assert(!site::proxy_header(h.data(),18,35));assert(site::proxy_header(h.data(),18,194));h[16]=2;assert(!site::proxy_header(h.data(),18,194));h[17]=8;h[16]=7;assert(site::proxy_header(h.data(),18,35));h[17]=9;assert(!site::proxy_header(h.data(),18,194));h[17]=8;h[1]=2;assert(!site::proxy_header(h.data(),18,194));
 h={};h[0]=h[4]=h[8]=1;h[12]=0x63;assert(site::meshtastic_header(h.data(),16,20));assert(!site::meshtastic_header(h.data(),15,20));assert(!site::meshtastic_header(h.data(),16,16));h[12]=0x64;assert(!site::meshtastic_header(h.data(),16,20));h[12]=0;assert(!site::meshtastic_header(h.data(),16,20));h[12]=0x63;std::fill_n(h.begin()+4,4,255);assert(!site::meshtastic_header(h.data(),16,20));
 assert(site::meshcore_path_offset(0x15)==1&&site::meshcore_path_offset(0x14)==5);assert(site::meshcore_header(0x15,0,5));assert(site::meshcore_header(0x14,0x45,17));assert(!site::meshcore_header(0x14,0x45,16));assert(!site::meshcore_header(0x15,0xc0,5));assert(!site::meshcore_header(0x55,0,5));assert(!site::meshcore_header(0x31,0,5));assert(!site::meshcore_header(0x15,0,187));assert(!site::meshcore_header(0x15,0xbf,200));
 auto profiles=site::profiles(868300,250,8,5,8,0x1424);assert(profiles[0].family==site::Family::Proxy&&profiles[3].family==site::Family::Meshtastic&&profiles[4].family==site::Family::MeshCore);
 site::Result sr;sr.rx_ok=sr.matched=6000;sr.preamble=sr.headers=sr.errors=6000;sr.observed_ms=120000;sr.packet(255);assert(site::report(profiles[3],sr,3).size()<255);
 std::cout<<"PASS: bounded structural header checks for Proxy, Meshtastic and MeshCore, malformed length/hop/path/version rejection and HA report size\n";
 std::cout<<"PASS: optimized LUT statistics match reference within one half-dB code over 10000 random bins; exact peak/floor/occupancy and single sample; bounded hold chunks\n";
 std::cout<<"PASS: passive survey plan, PLL conversion, linear-power mean, peak, floor, occupancy and bounded chunk framing\n";
}
