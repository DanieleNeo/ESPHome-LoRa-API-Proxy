#pragma once
#include "site_survey.h"
#include <cstddef>
namespace esphome::lora_gateway_survey::site_survey {
// This is a conservative structural check, NOT protocol authentication.
// Only the documented clear header is inspected; no identity or body is exported.
inline bool nonzero(const uint8_t *p,size_t n){for(size_t i=0;i<n;++i)if(p[i])return true;return false;}
inline bool all_ff(const uint8_t *p,size_t n){for(size_t i=0;i<n;++i)if(p[i]!=255)return false;return true;}
inline bool proxy_header(const uint8_t *p,size_t n,size_t len){
 return n>=18&&len>34&&len<=194&&p[0]==0x4c&&p[1]>=1&&p[1]<=4&&nonzero(p+8,4)&&nonzero(p+12,4)&&p[17]>=1&&p[17]<=(p[1]==2||p[1]==3?1:8)&&p[16]<p[17]&&(p[16]+1==p[17]||len==194);
}
inline bool meshtastic_header(const uint8_t *p,size_t n,size_t len){
 if(n<16||len<=16||len>255||!nonzero(p,4)||!nonzero(p+4,4)||all_ff(p+4,4)||!nonzero(p+8,4))return false;
 const auto limit=p[12]&7,start=p[12]>>5;
 return start!=0&&limit<=start; // conservative: excludes legacy/zero-hop-start frames
}
inline unsigned meshcore_path_offset(uint8_t header){return (header&3)==0||(header&3)==3?5:1;}
inline bool meshcore_header(uint8_t header,uint8_t path,size_t len){
 const unsigned type=(header>>2)&15, size_code=path>>6;
 const unsigned bytes=(path&63u)*(size_code+1u), prefix=meshcore_path_offset(header)+1u;
 return !(header&0xc0)&& (type<=11||type==15)&&size_code<3&&bytes<=64&&len>prefix+bytes&&len-prefix-bytes<=184;
}
}
