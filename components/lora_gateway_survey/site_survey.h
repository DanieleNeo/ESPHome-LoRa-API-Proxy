#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <algorithm>
#include <cmath>
namespace esphome::lora_gateway_survey::site_survey {
// Candidate PHYs and non-authenticated header evidence. Explicit-header LoRa RX only.
enum class Family : uint8_t { Generic, Proxy, Meshtastic, MeshCore };
inline const char *family_name(Family f){switch(f){case Family::Proxy:return "Proxy";case Family::Meshtastic:return "Meshtastic";case Family::MeshCore:return "MeshCore";default:return "Generic";}}
struct Profile {const char *name;uint32_t khz;uint32_t bw_hz;uint8_t bw,sf,cr,preamble;uint16_t sync;Family family=Family::Generic;};
constexpr unsigned COUNT=5, ROUNDS=2;
constexpr uint16_t RX_DONE=0x0002, PREAMBLE=0x0004, HEADER_VALID=0x0010, HEADER_ERR=0x0020, CRC_ERR=0x0040, IRQ_MASK=0x0076;
inline std::array<Profile,COUNT> profiles(uint32_t khz,float bw,uint8_t sf,uint8_t cr,uint8_t preamble,uint16_t sync){
 return {{{"Proxy PHY",khz,uint32_t(std::lround(bw*1000.f)),uint8_t(bw==7.81f?0:bw==10.42f?8:bw==15.63f?1:bw==20.83f?9:bw==31.25f?2:bw==41.67f?10:bw==62.5f?3:bw==125?4:bw==250?5:6),sf,uint8_t(cr-4),preamble,sync,Family::Proxy},
 {"Meshtastic Long Fast candidate",869525,250000,5,11,1,16,0x24b4,Family::Meshtastic},
 {"Meshtastic Medium Slow candidate",869525,250000,5,10,1,16,0x24b4,Family::Meshtastic},
 {"Meshtastic Medium Fast candidate",869525,250000,5,9,1,16,0x24b4,Family::Meshtastic},
 {"MeshCore Narrow candidate",869618,62500,3,8,4,16,0x1424,Family::MeshCore}}};
}
struct Result {
 uint32_t observed_ms=0,rx_ok=0,preamble=0,headers=0,errors=0;
 uint32_t matched=0,other=0,unread=0;
 uint8_t peak=255;bool has_peak=false;
 void record(uint16_t irq){preamble+=(irq&PREAMBLE)!=0;headers+=(irq&HEADER_VALID)!=0;errors+=(irq&(HEADER_ERR|CRC_ERR))!=0;rx_ok+=(irq&RX_DONE)&&!(irq&(HEADER_ERR|CRC_ERR));}
 void packet(uint8_t raw){peak=std::min(peak,raw);has_peak=true;}
};
inline std::string report(const Profile &p,const Result &r,unsigned slot=0){
 return std::string(p.name)+" | "+std::to_string(p.khz)+" kHz / SF"+std::to_string(p.sf)+" / BW "+std::to_string(p.bw_hz)+" Hz / CR4/"+std::to_string(p.cr+4)+" | observed "+std::to_string(r.observed_ms/1000u)+" s | RX "+std::to_string(r.rx_ok)+" | preamble "+std::to_string(r.preamble)+" | header "+std::to_string(r.headers)+" | errors "+std::to_string(r.errors)+" | peak "+(r.has_peak?"-"+std::to_string(r.peak/2)+(r.peak%2?".5":".0")+" dBm":"n/a")+" | slot "+std::to_string(slot+1)+" | "+family_name(p.family)+" "+std::to_string(r.matched)+" / other "+std::to_string(r.other)+" / unread "+std::to_string(r.unread);
}
}
