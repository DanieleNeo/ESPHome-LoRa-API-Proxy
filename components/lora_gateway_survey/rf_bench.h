#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
namespace esphome::lora_gateway_survey::rf_bench {
// Fixed test plan, independent of production survey settings. Repetitions are
// consecutive and use the same frequencies. No TX, packet decoding or NVS writes.
struct Case {const char *name;bool gfsk,xosc,fast,micro_busy;unsigned samples,settle_us,spacing_us,repeats;};
inline constexpr std::array<Case,12> CASES{{
 {"LORA_BASE_RC",false,false,false,false,8,15000,10000,1},
 {"LORA_HF_RC_MS",false,false,true,false,8,15000,10000,1},
 {"LORA_HF_RC",false,false,true,true,8,15000,10000,1},
 {"LORA_HF_XOSC",false,true,true,true,8,15000,10000,1},
 {"LORA_FAST_XOSC",false,true,true,true,8,1000,200,3},
 {"GFSK_XOSC_1",true,true,true,true,1,300,200,3},
 {"GFSK_XOSC_4",true,true,true,true,4,300,200,3},
 {"GFSK_XOSC_8",true,true,true,true,8,300,200,3},
 {"GFSK_XOSC_16",true,true,true,true,16,300,200,3},
 {"GFSK_XOSC_32",true,true,true,true,32,300,200,3},
 {"GFSK_SETTLE_8",true,true,true,true,8,1000,200,3},
 {"GFSK_REF_8",true,true,true,true,8,3000,1000,3},
}};
inline constexpr unsigned total_runs(){unsigned n=0;for(auto c:CASES)n+=c.repeats;return n;}
inline constexpr uint32_t FIRST=863000,LAST=870000,STEP=50,BINS=141;
inline constexpr unsigned SLICE_US=3000;
struct Stat {
 uint32_t n=0,min=0,max=0;uint64_t total=0;
 void add(int64_t us){if(us<0)return;const auto v=uint32_t(us);if(!n||v<min)min=v;if(v>max)max=v;++n;total+=v;}
 uint32_t avg() const{return n?uint32_t(total/n):0;}
};
enum Metric:unsigned {BUSY,SPI,STANDBY,CLEAR,FREQUENCY,RX,RSSI,RETUNE,BIN,SLICE,GAP,SPACING,SETTLE,STATS,COUNT};
inline constexpr std::array<const char*,COUNT> NAMES{{"busy_wait","spi_frame","standby","clear_irq","frequency","set_rx","rssi_read","retune","bin","loop_slice","loop_gap","sample_spacing","actual_settle","statistics"}};
struct Metrics {std::array<Stat,COUNT> stats{};int64_t last_sample=0,rx_ready=0;};
inline Metric opcode_metric(uint8_t op){switch(op){case 0x80:return STANDBY;case 0x02:return CLEAR;case 0x86:return FREQUENCY;case 0x82:return RX;default:return COUNT;}}
}
