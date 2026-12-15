#pragma once
#include "wire.h"
#include "channel.h"
namespace esphome::lora_api_wire {
// Snapshot-only envelope: impossible descriptor prefix (0,252), LE16 decoded
// length, then LZSS groups (one flag byte, up to 8 literal/match tokens).
// Match LE16: low 11 bits distance-1, high 5 bits length-3. Overlap allowed.
constexpr uint8_t COMPRESSED_MARKER=252;
constexpr size_t COMPRESSION_MIN=32, COMPRESSION_HEADER=4;
inline bool is_compressed(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==COMPRESSED_MARKER;}
inline uint32_t snapshot_airtime(size_t n,const Phy &phy){uint32_t t=0;for(size_t i=0;i<n;i+=CHUNK)t+=phy_airtime_ms(HEADER+TAG_SIZE+std::min(CHUNK,n-i),phy);return t;}
inline unsigned compression_hash(const Bytes &b,size_t p){return (unsigned(b[p])*251u+unsigned(b[p+1])*31u+b[p+2])&511u;}
inline bool compress_snapshot(const Bytes &raw,Bytes &out){
 if(raw.size()<COMPRESSION_MIN||raw.size()>MAX_DESCRIPTOR||is_compressed(raw))return false;
 Bytes b; b.reserve(raw.size());b={0,COMPRESSED_MARKER,uint8_t(raw.size()),uint8_t(raw.size()>>8)};
 // One previous position per bucket; fixed 1024-byte scratch, linear bounded work.
 std::array<uint16_t,512> last{};last.fill(UINT16_MAX);
 size_t p=0;
 while(p<raw.size()){
  const size_t flag=b.size();b.push_back(0);
  for(unsigned bit=0;bit<8&&p<raw.size();++bit){
   size_t length=0,distance=0;
   if(p+2<raw.size()){
    const auto old=last[compression_hash(raw,p)];
    if(old!=UINT16_MAX&&old<p){distance=p-old;const size_t limit=std::min<size_t>(34,raw.size()-p);while(length<limit&&raw[old+length]==raw[p+length])++length;}
   }
   const size_t consumed=length>=3?length:1;
   if(length>=3){const uint16_t token=uint16_t((length-3)<<11)|uint16_t(distance-1);b[flag]|=uint8_t(1u<<bit);b.push_back(uint8_t(token));b.push_back(uint8_t(token>>8));}
   else b.push_back(raw[p]);
   for(size_t i=p;i<p+consumed&&i+2<raw.size();++i)last[compression_hash(raw,i)]=uint16_t(i);
   p+=consumed;
   if(b.size()>=raw.size())return false; // no expansion, even transiently beyond bound + token
  }
 }
 out=std::move(b);return true;
}
inline bool decompress_snapshot(const Bytes &encoded,Bytes &out){
 if(!is_compressed(encoded)||encoded.size()<COMPRESSION_HEADER+2||encoded.size()>MAX_DESCRIPTOR)return false;
 const size_t n=size_t(encoded[2])|(size_t(encoded[3])<<8);
 if(n<COMPRESSION_MIN||n>MAX_DESCRIPTOR||encoded.size()>=n)return false;
 Bytes b;b.reserve(n);size_t p=COMPRESSION_HEADER;
 while(b.size()<n){
  if(p>=encoded.size())return false;
  const uint8_t flags=encoded[p++];unsigned bit=0;
  for(;bit<8&&b.size()<n;++bit){
   if(flags&(1u<<bit)){
    if(encoded.size()-p<2)return false;
    const uint16_t token=uint16_t(encoded[p])|(uint16_t(encoded[p+1])<<8);p+=2;
    const size_t distance=(token&2047u)+1,length=(token>>11)+3;
    if(distance>b.size()||length>n-b.size())return false;
    for(size_t i=0;i<length;++i){const uint8_t v=b[b.size()-distance];b.push_back(v);}
   }else{if(p>=encoded.size())return false;b.push_back(encoded[p++]);}
  }
  if((unsigned(flags)>>bit)!=0)return false;
 }
 if(p!=encoded.size()||is_compressed(b))return false;
 out=std::move(b);return true;
}
inline bool optimize_snapshot(Bytes &raw,const Phy &phy){Bytes compressed;if(!compress_snapshot(raw,compressed)||snapshot_airtime(compressed.size(),phy)>=snapshot_airtime(raw.size(),phy))return false;raw=std::move(compressed);return true;}
}
