#include "../components/lora_api_wire/ota_lzma_fixed.h"
#include <lzma.h>
#include <cassert>
#include <iostream>
#include <random>
#include <vector>
using esphome::lora_api_wire::ota::FixedLzma;
int main(){FixedLzma dec;std::mt19937 rng(815);std::array<uint8_t,4098> out{};std::array<uint8_t,8192> enc{};unsigned tested=0,neg=0;
 for(unsigned k=0;k<6000;k++){
  size_t n=k<4096?k+1:1+rng()%4096;std::vector<uint8_t> in(n);unsigned mode=k%7;
  for(size_t i=0;i<n;i++)in[i]=mode==0?0:mode==1?i%17:mode==2?rng()%8:mode==3?rng():mode==4?(i%97<80?i%13:rng()):mode==5?(i>100?in[i-97]:rng()):((i/32)%4);
  lzma_options_lzma opt{};assert(!lzma_lzma_preset(&opt,k%10));opt.dict_size=4096;opt.lc=3;opt.lp=0;opt.pb=2;
  lzma_filter f[]={{LZMA_FILTER_LZMA1,&opt},{LZMA_VLI_UNKNOWN,nullptr}};size_t en=0;assert(lzma_raw_buffer_encode(f,nullptr,in.data(),n,enc.data(),&en,enc.size())==LZMA_OK);
  if(en>4096)continue;
  out.fill(0xa5);assert(dec.decode(enc.data(),en,out.data()+1,n));assert(std::equal(in.begin(),in.end(),out.begin()+1));assert(out[0]==0xa5&&out[n+1]==0xa5);++tested;
  assert(!dec.decode(enc.data(),en-1,out.data()+1,n));++neg;
  if(en<4096){enc[en]=0;assert(!dec.decode(enc.data(),en+1,out.data()+1,n));++neg;}
  if(n>1){assert(!dec.decode(enc.data(),en,out.data()+1,n-1));++neg;}
  if(n<4096){assert(!dec.decode(enc.data(),en,out.data()+1,n+1));++neg;}
 }
 for(unsigned k=0;k<20000;k++){size_t n=1+rng()%4096,w=1+rng()%4096;for(size_t i=0;i<n;i++)enc[i]=rng();enc[0]=0;out.fill(0xa5);bool a=dec.decode(enc.data(),n,out.data()+1,w);assert(out[0]==0xa5&&out[w+1]==0xa5);if(a){std::vector<uint8_t> ref(w);lzma_options_lzma opt{};opt.dict_size=4096;opt.lc=3;opt.lp=0;opt.pb=2;lzma_filter f[]={{LZMA_FILTER_LZMA1,&opt},{LZMA_VLI_UNKNOWN,nullptr}};size_t ip=0,op=0;assert(lzma_raw_buffer_decode(f,nullptr,enc.data(),&ip,n,ref.data(),&op,w)==LZMA_OK&&ip==n&&op==w&&std::equal(ref.begin(),ref.end(),out.begin()+1));}}
 std::cout<<"PASS: fixed LZMA vs liblzma "<<tested<<" valid sectors, "<<neg<<" truncation/trailing/length cases, 20000 malformed/random streams, workspace="<<FixedLzma::WORKSPACE<<" bytes\n";
}
