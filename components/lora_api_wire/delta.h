#pragma once
#include "control.h"
namespace esphome::lora_api_wire {
// Delta format: 00 FD, schema u32, acknowledged base sequence u32,
// field mask u32, then typed values in ascending catalog order.
// A delta asserts unchanged values against exactly one accepted snapshot.
constexpr size_t DELTA_HEADER=14;
inline bool is_delta(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==253;}
inline bool state_equal(const Field &a,const Field &b){
 if(a.kind!=b.kind)return false;
 if(a.kind==EntityKind::Button)return true;
 if(a.kind==EntityKind::Light)return a.light_state==b.light_state;
 if(a.kind==EntityKind::Text)return a.text_valid==b.text_valid&&(!a.text_valid||a.text==b.text);
 return std::isfinite(a.value)==std::isfinite(b.value)&&(!std::isfinite(a.value)||a.value==b.value);
}
inline bool encode_delta(const Snapshot &base,const Snapshot &current,uint32_t base_seq,Bytes &out,uint32_t &mask){
 mask=0;const auto schema=schema_fingerprint(current);
 if(!base_seq||!current.extended||!base.extended||!schema||schema!=schema_fingerprint(base)||base.fields.size()!=current.fields.size()||current.fields.empty()||current.fields.size()>MAX_ENTITIES)return false;
 Bytes values;for(size_t i=0;i<current.fields.size();++i){const auto &f=current.fields[i];if(!state_equal(base.fields[i],f)){mask|=uint32_t(1)<<i;if(!put_typed_value(values,f))return false;}}
 if(!mask)return false;
 Bytes b{0,253};put32(b,schema);put32(b,base_seq);put32(b,mask);b.insert(b.end(),values.begin(),values.end());if(b.size()>MAX_DESCRIPTOR)return false;out=std::move(b);return true;
}
inline bool decode_delta(const Bytes &b,const Snapshot &base,uint32_t base_seq,Snapshot &out,uint32_t &mask){
 if(!is_delta(b)||b.size()<DELTA_HEADER||b.size()>MAX_DESCRIPTOR||!base.extended||base.fields.empty()||base.fields.size()>MAX_ENTITIES||!base_seq||get32(b.data()+6)!=base_seq)return false;
 const auto schema=schema_fingerprint(base);if(!schema||get32(b.data()+2)!=schema)return false;
 const uint32_t bits=get32(b.data()+10);if(!bits||(base.fields.size()<32&&(bits>>base.fields.size())))return false;
 Snapshot s=base;size_t p=DELTA_HEADER;for(size_t i=0;i<s.fields.size();++i)if(bits&(uint32_t(1)<<i)){auto &f=s.fields[i];if(f.kind==EntityKind::Button||!get_typed_value(b,p,f))return false;}
 if(p!=b.size())return false;
 out=std::move(s);mask=bits;return true;
}
}
