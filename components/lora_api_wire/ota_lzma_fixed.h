#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
namespace esphome::lora_api_wire::ota {
// Fixed raw LZMA1 decoder (lc=3, lp=0, pb=2). Independent implementation
// of the range-coded format, not the upstream SDK. Only independent sectors
// <=4096, explicit EOS, exact input/output, no external dictionary or recursion.
class FixedLzma {
 using Prob=uint16_t;
 struct Length {Prob choice[2],low[4][8],mid[4][8],high[256];};
 struct Models {
  Prob match[12][4],rep[12],g0[12],g1[12],g2[12],rep0long[12][4];
  Prob slot[4][64],special[10][32],align[16],literal[8][768];
  Length normal,repeat;
 };
 struct Range {
  const uint8_t *p;size_t n,pos=0;uint32_t range=0xffffffffu,code=0;bool ok=true;
  uint8_t byte(){if(pos>=n){ok=false;return 0;}return p[pos++];}
  bool init(){if(n<5||byte()!=0)return false;for(int i=0;i<4;i++)code=(code<<8)|byte();return ok&&code<range;}
  void normalize(){if(range<0x01000000u){range<<=8;code=(code<<8)|byte();}}
  unsigned bit(Prob &p){uint32_t bound=(range>>11)*p;unsigned b=code>=bound;
   if(b){range-=bound;code-=bound;p-=p>>5;}else{range=bound;p+=(2048-p)>>5;}normalize();return b;}
  unsigned tree(Prob *p,unsigned bits){unsigned s=1;for(unsigned i=0;i<bits;i++)s=(s<<1)|bit(p[s]);return s-(1u<<bits);}
  unsigned reverse(Prob *p,unsigned bits){unsigned s=1,v=0;for(unsigned i=0;i<bits;i++){auto b=bit(p[s]);s=(s<<1)|b;v|=b<<i;}return v;}
  uint32_t direct(unsigned bits){uint32_t v=0;for(unsigned i=0;i<bits;i++){range>>=1;unsigned b=code>=range;if(b)code-=range;v=(v<<1)|b;normalize();}return v;}
 };
 static void init_length(Length &l){for(auto &p:l.choice)p=1024;for(auto &a:l.low)for(auto &p:a)p=1024;for(auto &a:l.mid)for(auto &p:a)p=1024;for(auto &p:l.high)p=1024;}
 static void init(Models &m){
  for(auto &a:m.match)for(auto &p:a)p=1024;
  for(auto &a:m.rep0long)for(auto &p:a)p=1024;
  for(auto *a:{&m.rep,&m.g0,&m.g1,&m.g2})for(auto &p:*a)p=1024;
  for(auto &a:m.slot)for(auto &p:a)p=1024;
  for(auto &a:m.special)for(auto &p:a)p=1024;
  for(auto &p:m.align)p=1024;
  for(auto &a:m.literal)for(auto &p:a)p=1024;
  init_length(m.normal);init_length(m.repeat);
 }
 static unsigned length(Range &r,Length &l,unsigned ps){if(!r.bit(l.choice[0]))return 2+r.tree(l.low[ps],3);if(!r.bit(l.choice[1]))return 10+r.tree(l.mid[ps],3);return 18+r.tree(l.high,8);}
 public:
 static constexpr size_t WORKSPACE=sizeof(Models);
 bool decode(const uint8_t *p,size_t n,uint8_t *out,size_t expected){
  if(!p||!out||n<5||n>4096||!expected||expected>4096)return false;
  // One bounded, temporary allocation. Output itself is the dictionary.
  std::unique_ptr<Models> m(new(std::nothrow) Models);if(!m)return false;init(*m);
  Range r{p,n};if(!r.init())return false;
  unsigned state=0;uint32_t rep[4]={0,0,0,0};size_t w=0;
  while(r.ok){unsigned ps=w&3;
   if(!r.bit(m->match[state][ps])){
    if(w>=expected)return false;
    auto *lit=m->literal[w?out[w-1]>>5:0];unsigned s=1;
    if(state>=7){if(rep[0]>=w)return false;unsigned match=out[w-rep[0]-1];
     do {unsigned mb=(match>>7)&1;match<<=1;unsigned b=r.bit(lit[((1+mb)<<8)+s]);s=(s<<1)|b;if(b!=mb)break;}while(s<256);
    }
    while(s<256)s=(s<<1)|r.bit(lit[s]);
    if(!r.ok)return false;
    out[w++]=uint8_t(s);state=state<4?0:state<10?state-3:state-6;continue;
   }
   unsigned len;
   if(r.bit(m->rep[state])){
    if(!r.bit(m->g0[state])){
     if(!r.bit(m->rep0long[state][ps])){len=1;state=state<7?9:11;}
     else {len=length(r,m->repeat,ps);state=state<7?8:11;}
    }else{
     uint32_t d;if(!r.bit(m->g1[state]))d=rep[1];else {if(!r.bit(m->g2[state]))d=rep[2];else{d=rep[3];rep[3]=rep[2];}rep[2]=rep[1];}rep[1]=rep[0];rep[0]=d;
     len=length(r,m->repeat,ps);state=state<7?8:11;
    }
   }else{
    len=length(r,m->normal,ps);state=state<7?7:10;
    unsigned slot=r.tree(m->slot[std::min(len-2,3u)],6);uint32_t d=slot;
    if(slot>=4){unsigned bits=(slot>>1)-1;d=(2u|(slot&1))<<bits;
     if(slot<14)d+=r.reverse(m->special[slot-4],bits);
     else d+=(r.direct(bits-4)<<4)|r.reverse(m->align,4);
    }
    if(d==0xffffffffu)return r.ok&&len==2&&w==expected&&r.pos==n&&r.code==0;
    rep[3]=rep[2];rep[2]=rep[1];rep[1]=rep[0];rep[0]=d;
   }
   if(!r.ok||rep[0]>=w||len>expected-w)return false;
   for(unsigned i=0;i<len;i++){out[w]=out[w-rep[0]-1];++w;}
  }
  return false;
 }
};
static_assert(FixedLzma::WORKSPACE<=20*1024,"bounded LZMA probability workspace");
}
