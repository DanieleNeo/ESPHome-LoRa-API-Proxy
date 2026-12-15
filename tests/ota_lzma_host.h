#pragma once
#include <lzma.h>
#include <cstddef>
#include <cstdlib>
#include <limits>
// Reference host backend only. Fixed parameters, exact input/output, bounded
// allocation. Do not link liblzma into ESPHome without target qualification.
struct HostLzma {
 size_t peak=0,used=0;static constexpr size_t CAP=128*1024;
 static void *alloc(void *opaque,size_t count,size_t size){
  auto &self=*static_cast<HostLzma*>(opaque);
  if(size&&count>std::numeric_limits<size_t>::max()/size)return nullptr;
  const size_t n=count*size;
  if(n>CAP-self.used)return nullptr;
  auto *raw=static_cast<size_t*>(std::malloc(n+sizeof(std::max_align_t)));
  if(!raw)return nullptr;
  *raw=n;self.used+=n;self.peak=std::max(self.peak,self.used);
  return reinterpret_cast<unsigned char*>(raw)+sizeof(std::max_align_t);
 }
 static void free(void *opaque,void *ptr){if(!ptr)return;auto &self=*static_cast<HostLzma*>(opaque);auto *raw=reinterpret_cast<size_t*>(static_cast<unsigned char*>(ptr)-sizeof(std::max_align_t));self.used-=*raw;std::free(raw);}
 bool decode(const uint8_t *p,size_t n,uint8_t *out,size_t expected){
  if(!p||!out||!n||!expected||expected>4096||n>4096)return false;
  lzma_options_lzma opt{};opt.dict_size=4096;opt.lc=3;opt.lp=0;opt.pb=2;
  lzma_filter filters[]={{LZMA_FILTER_LZMA1,&opt},{LZMA_VLI_UNKNOWN,nullptr}};
  lzma_allocator a{alloc,free,this};size_t ip=0,op=0;
  const auto r=lzma_raw_buffer_decode(filters,&a,p,&ip,n,out,&op,expected);
  return r==LZMA_OK&&ip==n&&op==expected&&used==0;
 }
};
