#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
namespace esphome::lora_api_wire::ota {
// Independent sector records. Standard raw LZ4 block, no dictionary or frame.
// Output is caller-owned scratch; on failure its contents are unspecified.
constexpr size_t COMPRESSION_BLOCK_MAX=4096;
enum class BlockCodec:uint8_t { Raw=0, Lz4=1 };
inline bool decode_block(BlockCodec codec,const uint8_t *in,size_t n,uint8_t *out,size_t expected){
 if(!in||!out||!expected||expected>COMPRESSION_BLOCK_MAX||!n||n>expected)return false;
 if(codec==BlockCodec::Raw){if(n!=expected)return false;std::copy_n(in,n,out);return true;}
 if(codec!=BlockCodec::Lz4||n>=expected)return false;
 size_t p=0,q=0,last_match=0;bool matched=false;
 auto length=[&](size_t base,size_t &v){v=base;if(base==15){uint8_t x;do{if(p>=n)return false;x=in[p++];v+=x;if(v>expected)return false;}while(x==255);}return true;};
 while(p<n){
  const uint8_t token=in[p++];size_t literals=0;
  if(!length(token>>4,literals)||literals>n-p||literals>expected-q)return false;
  std::copy_n(in+p,literals,out+q);p+=literals;q+=literals;
  if(p==n)return q==expected&&(!matched||(literals>=5&&expected-last_match>=12));
  if(n-p<2)return false;
  const size_t distance=size_t(in[p])|(size_t(in[p+1])<<8);p+=2;
  size_t match=0;if(!distance||distance>q||!length(token&15,match)||expected-q<4||match>expected-q-4)return false;
  matched=true;last_match=q;match+=4;
  for(size_t i=0;i<match;++i){out[q]=out[q-distance];++q;}
 }
 return false;
}
} // namespace
