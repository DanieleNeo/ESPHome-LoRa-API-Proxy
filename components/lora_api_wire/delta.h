#pragma once
#include "control.h"
#include "property_schema.h"
namespace esphome::lora_api_wire {
// Delta format: 00 FA, schema u32, acknowledged base sequence u32,
// field mask ceil(catalog_count/8) bytes, then scalar values or composite property masks and values in ascending catalog order.
// A delta asserts unchanged values against exactly one accepted snapshot.
constexpr size_t DELTA_PREFIX=10;
inline size_t delta_mask_bytes(size_t count){return (count+7)/8;}
inline bool is_delta(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==250;}
inline bool state_equal(const Field &a,const Field &b){return entity_state_equal(a,b);}
inline bool encode_delta(const Snapshot &base,const Snapshot &current,uint32_t base_seq,Bytes &out,uint32_t &mask){
 mask=0;const auto schema=schema_fingerprint(current);
 if(!base_seq||!current.extended||!base.extended||!schema||schema!=schema_fingerprint(base)||base.fields.size()!=current.fields.size()||current.fields.empty()||current.fields.size()>MAX_ENTITIES)return false;
 Bytes values;for(size_t i=0;i<current.fields.size();++i){const auto &f=current.fields[i];if(!state_equal(base.fields[i],f)){const auto *schema_def=entity_schema(f.kind);if(!schema_def||!has_entity_state(f.kind))return false;
 const auto *layout=property_layout(schema_def->state);
 if(layout){Bytes before,after;if(!put_typed_value(before,base.fields[i])||!put_typed_value(after,f))return false;if(before==after)continue;if(!put_property_delta(*layout,before,after,values))return false;}
 else if(!put_typed_value(values,f))return false;
 mask|=uint32_t(1)<<i;}}
 if(!mask)return false;
 Bytes b{0,250};put32(b,schema);put32(b,base_seq);for(size_t i=0;i<delta_mask_bytes(current.fields.size());++i)b.push_back(uint8_t(mask>>(8*i)));b.insert(b.end(),values.begin(),values.end());if(b.size()>MAX_DESCRIPTOR)return false;out=std::move(b);return true;
}
inline bool decode_delta(const Bytes &b,const Snapshot &base,uint32_t base_seq,Snapshot &out,uint32_t &mask){
 if(!is_delta(b)||b.size()<DELTA_PREFIX+1||b.size()>MAX_DESCRIPTOR||!base.extended||base.fields.empty()||base.fields.size()>MAX_ENTITIES||!base_seq||get32(b.data()+6)!=base_seq)return false;
 const auto schema=schema_fingerprint(base);if(!schema||get32(b.data()+2)!=schema)return false;
 const size_t width=delta_mask_bytes(base.fields.size());if(b.size()<DELTA_PREFIX+width)return false;
 uint32_t bits=0;for(size_t i=0;i<width;++i)bits|=uint32_t(b[DELTA_PREFIX+i])<<(8*i);if(!bits||(base.fields.size()<32&&(bits>>base.fields.size())))return false;
 Snapshot s=base;size_t p=DELTA_PREFIX+width;for(size_t i=0;i<s.fields.size();++i)if(bits&(uint32_t(1)<<i)){auto &f=s.fields[i];const auto *schema_def=entity_schema(f.kind);if(!schema_def||!has_entity_state(f.kind))return false;
 const auto *layout=property_layout(schema_def->state);
 if(layout){Bytes before,merged;if(!put_typed_value(before,f)||!get_property_delta(*layout,b,p,before,merged))return false;size_t offset=0;if(!get_typed_value(merged,offset,f)||offset!=merged.size())return false;}
 else if(!get_typed_value(b,p,f))return false;}
 if(p!=b.size())return false;
 out=std::move(s);mask=bits;return true;
}
}
