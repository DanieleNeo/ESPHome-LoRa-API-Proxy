#pragma once
#include "ota_manifest.h"
namespace esphome::lora_api_wire::ota {
// Independent sector instruction stream: 0=literal (u16 length, bytes),
// 1=copy (u16 length, u32 offset into immutable running image). No implicit output.
constexpr size_t DELTA_MAX=4096;
enum class UpdateCodec:uint8_t { Raw=0, Lzma=2, Delta=3, DeltaLzma=4 };
// Base must expose image_size(), read(offset,p,n), and hash_image(size,digest). Caller binds
// it to the immutable running partition for the entire transfer.
class DeltaBase {
 public:
  template<class Base> bool open(Base &base,uint32_t size,const Digest &expected){
    size_=0;owner_=nullptr;Digest actual{};
    if(!size||size!=base.image_size()||!nonzero(expected)||!base.hash_image(size,actual)||actual!=expected)return false;
    size_=size;owner_=&base;return true;
  }
  template<class Base> bool matches(Base &base)const{return size_&&owner_==&base;}
  uint32_t size()const{return size_;}
 private: uint32_t size_=0;const void *owner_=nullptr;
};
template<class Base> bool decode_delta(const uint8_t *p,size_t n,uint8_t *out,size_t expected,const DeltaBase &identity,Base &base){
 if(!p||!out||!n||n>DELTA_MAX||!expected||expected>DELTA_MAX||!identity.matches(base))return false;
 size_t pos=0,w=0;
 while(pos<n){
  if(n-pos<3)return false;
  const uint8_t op=p[pos++];const size_t len=read_le(p+pos,2);pos+=2;
  if(!len||len>expected-w)return false;
  if(op==0){if(len>n-pos)return false;std::copy_n(p+pos,len,out+w);pos+=len;}
  else if(op==1){if(n-pos<4)return false;const uint32_t off=read_le(p+pos,4);pos+=4;if(off>identity.size()||len>identity.size()-off||!base.read(off,out+w,len))return false;}
  else return false;
  w+=len;
 }
 return w==expected;
}
} // namespace
