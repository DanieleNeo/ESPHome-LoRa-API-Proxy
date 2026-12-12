#include "../components/lora_survey/survey_core.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_survey;
int main(){
 assert(valid_plan(863000,870000,50));assert(!valid_plan(863000,870000,25));assert(!valid_plan(862000,870000,50));assert(!valid_plan(863000,870000,55));
 assert(pll_word(868300)==uint32_t(std::lround(868300000.0*33554432.0/32000000.0)));
 auto b=summarize({200,200,200,200},190);assert(b.mean==200&&b.peak==200&&b.floor==200&&b.occupancy==0);
 b=summarize({200,200,160,200},190);assert(b.mean<180&&b.peak==160&&b.floor==200&&b.occupancy==25);
 std::vector<Bin> bins(141,b);auto c=encode_chunk(4294967295u,4294967295u,863000,50,bins,0);assert(c.size()<255&&c.find(":24:")!=std::string::npos);assert(encode_chunk(1,1,863000,50,bins,5).find(":21:")!=std::string::npos);
 assert(encode_chunk(1,1,863000,50,std::vector<Bin>(1,b),5).find(":0:")!=std::string::npos);
 std::cout<<"PASS: passive survey plan, PLL conversion, linear-power mean, peak, floor, occupancy and bounded chunk framing\n";
}
