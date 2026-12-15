#include "../components/lora_api_wire/compression.h"
#include "../components/lora_api_wire/delta.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace esphome::lora_api_wire;
int main(){
 std::mt19937 rng(12345);const Phy slow{868300,125,9,5,8};
 unsigned count=0;
 for(size_t n=1;n<=MAX_DESCRIPTOR;++n){
  for(unsigned pattern=0;pattern<4;++pattern){
   Bytes b(n);for(size_t i=0;i<n;++i)b[i]=pattern==0?uint8_t(rng()):pattern==1?uint8_t(i%17):pattern==2?42:uint8_t((i%33)<20?i%5:rng());
   if(is_compressed(b))b[1]=0;
   Bytes c=b;bool selected=optimize_snapshot(c,slow);assert(snapshot_airtime(c.size(),slow)<=snapshot_airtime(b.size(),slow));
   if(selected){Bytes decoded;assert(decompress_snapshot(c,decoded)&&decoded==b);assert(c.size()<b.size());assert(snapshot_airtime(c.size(),slow)<snapshot_airtime(b.size(),slow));++count;
    if(n%31==0){for(size_t i=0;i<c.size();++i){Bytes cut(c.begin(),c.begin()+i),out{42};assert(!decompress_snapshot(cut,out)&&out==Bytes{42});}Bytes extra=c;extra.push_back(0);assert(!decompress_snapshot(extra,decoded));}
   }else assert(c==b);
  }
 }
 Bytes out{42};assert(!decompress_snapshot({0,252,1,5,1,0,0},out)&&out==Bytes{42}); // invalid back reference
 assert(!decompress_snapshot({0,252,1,6,0,0},out)); // exceeds max
 Bytes repeat(MAX_DESCRIPTOR,42),c=repeat;assert(optimize_snapshot(c,slow));assert(c.size()<100);assert(decompress_snapshot(c,out)&&out==repeat);
 Bytes small(18,42);assert(!optimize_snapshot(small,slow));
 // Fuzz arbitrary authenticated envelopes: acceptance must produce bounded output.
 for(unsigned i=0;i<20000;++i){Bytes fuzz(4+rng()%100);for(auto &v:fuzz)v=uint8_t(rng());fuzz[0]=0;fuzz[1]=252;Bytes decoded{42};if(decompress_snapshot(fuzz,decoded)){assert(decoded.size()<=MAX_DESCRIPTOR&&!is_compressed(decoded));}else assert(decoded==Bytes{42});}
 // All catalog widths, highest index, exact reconstruction, old marker rejection.
 for(unsigned n=1;n<=MAX_ENTITIES;++n){Snapshot base{"node","Node",{}};base.extended=true;for(unsigned i=0;i<n;++i)base.fields.emplace_back("s"+std::to_string(i),"Sensor","","",2,0);auto changed=base;changed.fields.back().value=1;Bytes d;uint32_t mask=0;assert(encode_delta(base,changed,42,d,mask)&&mask==(uint32_t(1)<<(n-1)));assert(d.size()==10+(n+7)/8+4);Snapshot decoded;assert(decode_delta(d,base,42,decoded,mask)&&decoded.fields.back().value==1);d[1]=253;assert(!decode_delta(d,base,42,decoded,mask));d[1]=251;assert(!decode_delta(d,base,42,decoded,mask));}
 std::cout<<"PASS: compact delta bitmap 1-4 bytes, all 32 catalog sizes, obsolete marker rejected\n";
 std::cout<<"PASS: adaptive LZSS round-trip, strict airtime gain, raw fallback ("<<count<<" compressed cases / 5120), bounded malformed/truncated inputs and 20000 fuzz cases\n";
}
