#include "../components/lora_api_wire/delta.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace esphome::lora_api_wire;
// Exact alpha14 algorithm, including the neutral state validation and limits.
uint32_t reference(Snapshot s){for(auto &f:s.fields){f.value=0;f.text.clear();f.text_valid=true;f.light_state={};f.climate_state={255};}Bytes b;if(!((s.extended||typed(s))?encode_typed(s,b):encode(s,b)))return 0;uint32_t h=2166136261u;for(auto v:b){h^=v;h*=16777619u;}return h;}
int main(){Snapshot s{"node","Test",{}};s.extended=true;for(unsigned i=0;i<13;++i){Field f{"e"+std::to_string(i),"Entity "+std::to_string(i),"","",0,0};f.kind=EntityKind(i);if(i==2){f.text_valid=true;f.text="text";}if(i==5){f.minimum=0;f.maximum=100;f.step=1;}if(i==6)f.options={"First","Second"};if(i==7)f.light_modes={35};if(i==9){f.climate_modes=1;f.minimum=10;f.maximum=30;f.step=.5;}if(i==10){f.actuator_traits=2;f.fan_speed_count=100;}s.fields.push_back(std::move(f));}
 assert(schema_fingerprint(s)&&schema_fingerprint(s)==reference(s));std::mt19937 rng(15);for(unsigned n=0;n<2000;++n){auto x=s;for(auto &f:x.fields){f.value=float(rng());f.text=std::string(rng()%80,'x');for(auto &v:f.light_state)v=uint8_t(rng());for(auto &v:f.climate_state)v=uint8_t(rng());}x.fields[rng()%13].name=std::to_string(rng());assert(schema_fingerprint(x)==reference(x));}
 auto bad=s;bad.fields[6].options={"duplicate","duplicate"};assert(!schema_fingerprint(bad));bad=s;bad.fields[7].light_modes={35,35};assert(!schema_fingerprint(bad));bad=s;bad.fields[0].id=bad.fields[1].id;assert(!schema_fingerprint(bad));bad=s;bad.fields[0].id="Invalid";assert(!schema_fingerprint(bad));
 s.extended=false;s.fields.resize(6);assert(schema_fingerprint(s)==reference(s));s.fields.resize(1);assert(schema_fingerprint(s)==reference(s));
 // Eight independently bound peers, tail-first reception, interleaving, duplicate and replay.
 std::array<Assembly,8> peers{};std::array<Bytes,8> outputs{};for(unsigned j=0;j<8;++j){for(unsigned i=0;i<8;++i){const unsigned idx=j==0?7:j-1;Header h{{1,2,3,4,5,uint8_t(i)},1,1,uint8_t(idx),8,4};Bytes p(idx==7?57:CHUNK,uint8_t(i*8+idx));assert(peers[i].accept(h,p,100+j,outputs[i])==(j==7));assert(!peers[i].accept(h,p,100+j,outputs[i]));}}
 for(unsigned i=0;i<8;++i){assert(outputs[i].size()==7*CHUNK+57&&peers[i].buffer.empty());for(size_t j=0;j<outputs[i].size();++j)assert(outputs[i][j]==i*8+j/CHUNK);Header h{{1,2,3,4,5,uint8_t(i)},1,2,0,1,4};Bytes small{1,2,3};assert(peers[i].accept(h,small,200,outputs[i])&&outputs[i]==small);}
 std::cout<<"PASS: neutral fingerprints equal reference for 13 families, 2000 randomized state/metadata cases; duplicate/invalid schema rejection, eight simultaneous 8-fragment assemblies tail-first, replay and next single-fragment state\n";
}
