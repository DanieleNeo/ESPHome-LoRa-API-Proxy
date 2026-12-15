#pragma once
#include "entity_schema.h"
namespace esphome::lora_api_wire {
// Fixed-width properties in the canonical full-state codec, in wire order.
// A multi-byte value is atomic (e.g. float32 or temperature in mired).
struct PropertyLayout {
 std::array<uint8_t,16> widths{};
 uint8_t count=0;
 constexpr size_t size() const {size_t n=0;for(size_t i=0;i<count;++i)n+=widths[i];return n;}
 constexpr size_t mask_bytes() const {return (count+7)/8;}
 constexpr uint16_t mask() const {return uint16_t((uint32_t(1)<<count)-1);}
};
inline constexpr PropertyLayout LIGHT_PROPERTIES{{1,1,1,1,1,1,1,1,1,1,2},11};
inline constexpr PropertyLayout COVER_PROPERTIES{{1,1,1},3};
inline constexpr PropertyLayout CLIMATE_PROPERTIES{{1,1,4,4,4},5};
static_assert(LIGHT_PROPERTIES.size()==12&&COVER_PROPERTIES.size()==3&&CLIMATE_PROPERTIES.size()==14,"Property layout must match canonical codec");
inline constexpr PropertyLayout FAN_PROPERTIES{{1,2},2};
inline constexpr PropertyLayout VALVE_PROPERTIES{{1,1},2};
inline constexpr const PropertyLayout *property_layout(StateEncoding e){
 switch(e){case StateEncoding::Light:return &LIGHT_PROPERTIES;case StateEncoding::Cover:return &COVER_PROPERTIES;case StateEncoding::Climate:return &CLIMATE_PROPERTIES;case StateEncoding::Fan:return &FAN_PROPERTIES;case StateEncoding::Valve:return &VALVE_PROPERTIES;default:return nullptr;}
}
// Command layouts use flag order, not C++ member order. RGB is a single
// atomic property (three float32 values). Absent command values are zero.
inline constexpr PropertyLayout LIGHT_COMMAND_PROPERTIES{{1,4,12,4,4,4,4,1,4,4},10};
inline constexpr PropertyLayout CLIMATE_COMMAND_PROPERTIES{{1,4,4,4},4};
static_assert(LIGHT_COMMAND_PROPERTIES.size()==42&&CLIMATE_COMMAND_PROPERTIES.size()==13,"Command property sizes");
inline bool put_selected_properties(const PropertyLayout &layout,uint16_t mask,const Bytes &current,Bytes &out){
 if(!mask||(mask&~layout.mask())||current.size()!=layout.size())return false;
 for(size_t i=0;i<layout.mask_bytes();++i)out.push_back(uint8_t(mask>>(8*i)));
 size_t p=0;for(size_t i=0;i<layout.count;++i){const size_t n=layout.widths[i];if(mask&(1u<<i))out.insert(out.end(),current.begin()+p,current.begin()+p+n);p+=n;}
 return true;
}
inline bool get_selected_properties(const PropertyLayout &layout,const Bytes &input,size_t &pos,const Bytes &base,Bytes &out,uint16_t &selected){
 if(base.size()!=layout.size()||pos>input.size()||input.size()-pos<layout.mask_bytes())return false;
 size_t p=pos;uint16_t mask=0;for(size_t i=0;i<layout.mask_bytes();++i)mask|=uint16_t(input[p++])<<(8*i);
 if(!mask||(mask&~layout.mask()))return false;
 Bytes result=base;size_t offset=0;
 for(size_t i=0;i<layout.count;++i){const size_t n=layout.widths[i];if(mask&(1u<<i)){if(input.size()-p<n)return false;std::copy_n(input.begin()+p,n,result.begin()+offset);p+=n;}offset+=n;}
 out=std::move(result);pos=p;selected=mask;return true;
}
// Stateless and scalar fields have no nested bitmap. Composite fields share
// the same generic differ/merge engine, independent of ESPHome types.
inline bool put_property_delta(const PropertyLayout &layout,const Bytes &base,const Bytes &current,Bytes &out){
 if(base.size()!=layout.size()||current.size()!=layout.size())return false;
 uint16_t mask=0;size_t p=0;
 for(size_t i=0;i<layout.count;++i){const size_t n=layout.widths[i];if(!std::equal(base.begin()+p,base.begin()+p+n,current.begin()+p))mask|=uint16_t(1u<<i);p+=n;}
 return put_selected_properties(layout,mask,current,out);
}
inline bool get_property_delta(const PropertyLayout &layout,const Bytes &input,size_t &pos,const Bytes &base,Bytes &out){
 uint16_t mask=0;return get_selected_properties(layout,input,pos,base,out,mask);
}
}
