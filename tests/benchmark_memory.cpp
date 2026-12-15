// Single-threaded host allocation benchmark: requested bytes, not allocator overhead.
#include "components/lora_api_wire/delta.h"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstddef>
#include <new>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace {struct alignas(std::max_align_t) Block {size_t size;};size_t live=0,peak=0,calls=0,volume=0;void reset(){peak=live;calls=volume=0;} }
void *operator new(size_t n){auto *p=static_cast<Block*>(std::malloc(sizeof(Block)+(n?n:1)));if(!p)throw std::bad_alloc();p->size=n;live+=n;peak=std::max(peak,live);++calls;volume+=n;return p+1;}
void operator delete(void *ptr) noexcept {if(ptr){auto *p=static_cast<Block*>(ptr)-1;live-=p->size;std::free(p);}}
void operator delete(void *p,size_t) noexcept {::operator delete(p);}
void *operator new[](size_t n){return ::operator new(n);}void operator delete[](void *p) noexcept {::operator delete(p);}void operator delete[](void *p,size_t) noexcept {::operator delete(p);}
Snapshot catalog(unsigned count){Snapshot s{"node","Test node",{}};s.extended=true;for(unsigned i=0;i<count;++i){Field f{"s"+std::to_string(i),"Meter "+std::to_string(i),"kWh","",2,float(i)};f.icon="mdi:flash";s.fields.push_back(std::move(f));}return s;}
Snapshot mixed(){auto s=catalog(8);for(unsigned i=0;i<13;++i){Field f{"ent_"+std::to_string(i),"Entity "+std::to_string(i),"","",0,0};f.kind=EntityKind(i);if(i==2){f.text_valid=true;f.text=std::string(45,'x');}if(i==5){f.minimum=0;f.maximum=100;f.step=1;}if(i==6)f.options={"Option with longer text 1","Option with longer text 2"};if(i==7)f.light_modes={35};if(i==9){f.climate_modes=1;f.minimum=10;f.maximum=30;f.step=.5;}if(i==10){f.actuator_traits=2;f.fan_speed_count=100;}s.fields.push_back(std::move(f));}return s;}
template<class F> void measure(const char *label,unsigned n,F f){const size_t start=live;reset();auto t=std::chrono::steady_clock::now();for(unsigned i=0;i<n;++i)f(i);auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-t).count();const auto a=calls,v=volume,p=peak-start,l=live-start;std::cout<<label<<","<<n<<","<<a<<","<<v<<","<<p<<","<<l<<","<<us<<"\n";}
int main(){auto s=catalog(32),m=mixed();auto h=schema_fingerprint(s),hm=schema_fingerprint(m);assert(h&&hm);std::cout<<"case,iterations,allocations,allocated_bytes,peak_extra_bytes,retained_extra_bytes,elapsed_us\n";
 measure("fingerprint32",10000,[&](unsigned){assert(schema_fingerprint(s)==h);});
 measure("fingerprint_mixed",10000,[&](unsigned){assert(schema_fingerprint(m)==hm);});
 Bytes raw;assert(encode_modern(s,raw));measure("decode32",1000,[&](unsigned){Snapshot d;bool modern=false;assert(decode_snapshot(raw,d,modern)&&d.fields.size()==32);});
 auto next=s;next.fields[0].value=3;measure("delta32",1000,[&](unsigned){Bytes b;uint32_t mask=0;assert(encode_delta(s,next,1,b,mask));Snapshot d;assert(decode_delta(b,s,1,d,mask)&&d.fields[0].value==3);});
 std::array<Assembly,8> peers{};Bytes part(CHUNK,7),tail(57,9);measure("assembly8x8",1,[&](unsigned){for(unsigned i=0;i<8;i++){Bytes out;Header h{{1,2,3,4,5,uint8_t(i)},1,1,7,8,4};assert(!peers[i].accept(h,tail,1,out));for(unsigned j=0;j<7;j++){h.index=j;assert(peers[i].accept(h,part,2+j,out)==(j==6));}assert(out.size()==7*CHUNK+57&&out.back()==9);}});
 std::cout<<"sizeof_Assembly,"<<sizeof(Assembly)<<"\n";
 // Eight simultaneous 32-field descriptors, independent peer baselines.
 std::array<Snapshot,8> descriptors;measure("eight_descriptors",1,[&](unsigned){for(auto &d:descriptors){bool modern=false;assert(decode_snapshot(raw,d,modern)&&d.fields.size()==32);}});
}
