#include "../components/lora_api_wire/delta.h"
#include "../components/lora_api_wire/compression.h"
#include <cassert>
#include <iostream>
#include <random>
using namespace esphome::lora_api_wire;
static void exhaustive(const PropertyLayout &l){
 Bytes base(l.size(),0);for(uint16_t mask=1;mask<=l.mask();++mask){Bytes next=base;size_t off=0,selected=0;for(size_t i=0;i<l.count;++i){if(mask&(1u<<i)){for(size_t j=0;j<l.widths[i];++j)next[off+j]=uint8_t(i+j+1);selected+=l.widths[i];}off+=l.widths[i];}
 Bytes encoded;assert(put_property_delta(l,base,next,encoded)&&encoded.size()==l.mask_bytes()+selected);assert(encoded[0]==uint8_t(mask));if(l.mask_bytes()==2)assert(encoded[1]==uint8_t(mask>>8));size_t p=0;Bytes merged;assert(get_property_delta(l,encoded,p,base,merged)&&p==encoded.size()&&merged==next);
 for(size_t n=0;n<encoded.size();++n){Bytes truncated(encoded.begin(),encoded.begin()+n),out{42};p=0;assert(!get_property_delta(l,truncated,p,base,out)&&p==0&&out==Bytes{42});}
 }
 Bytes invalid(l.mask_bytes(),0);size_t pos=0;Bytes result{42};assert(!get_property_delta(l,invalid,pos,base,result)&&result==Bytes{42});invalid.back()=128;assert(!get_property_delta(l,invalid,pos,base,result));
}
static Snapshot sample(){Snapshot s{"node","Node",{{"lamp","Lamp","","",0,1},{"cover","Cover","","",0,pack24(20,70,1)},{"climate","Climate","","",1,3}}};s.extended=true;auto &l=s.fields[0];l.kind=EntityKind::Light;l.light_modes={35,11};l.minimum=153;l.maximum=500;l.light_state={35,1,128,255,255,0,0,0,0,0,250,0};auto &c=s.fields[1];c.kind=EntityKind::Cover;c.cover_traits=63;auto &t=s.fields[2];t.kind=EntityKind::Climate;t.climate_modes=9;t.climate_flags=CL_CURRENT|CL_ACTION;t.minimum=10;t.maximum=30;t.step=.5f;climate_set_state(t,3,4,20.5,22,NAN);return s;}
int main(){
 for(auto layout:{LIGHT_PROPERTIES,COVER_PROPERTIES,CLIMATE_PROPERTIES,LIGHT_COMMAND_PROPERTIES,CLIMATE_COMMAND_PROPERTIES})exhaustive(layout);
 auto base=sample(),next=base;next.fields[0].light_state[2]=200;next.fields[1].value=pack24(20,70,0);climate_set_state(next.fields[2],3,4,21.5,22,NAN);
 Bytes d;uint32_t mask=0;Snapshot out;assert(encode_delta(base,next,7,d,mask)&&mask==7&&d.size()==21); // 11 + 3 + 2 + 5
 assert(decode_delta(d,base,7,out,mask)&&mask==7);for(size_t i=0;i<3;++i)assert(state_equal(out.fields[i],next.fields[i]));
 for(size_t n=0;n<d.size();++n){Snapshot unchanged=base;uint32_t sentinel=99;assert(!decode_delta(Bytes(d.begin(),d.begin()+n),base,7,unchanged,sentinel)&&sentinel==99&&state_equal(unchanged.fields[0],base.fields[0]));}
 auto bad=d;bad[12]=128;assert(!decode_delta(bad,base,7,out,mask));bad=d;bad[11]=0;bad[12]=0;assert(!decode_delta(bad,base,7,out,mask));bad=d;bad[1]=251;assert(!decode_delta(bad,base,7,out,mask));
 // Only the high bitmap byte set: CT is atomic little endian (two bytes).
 next=base;next.fields[0].light_state[10]=44;next.fields[0].light_state[11]=1;assert(encode_delta(base,next,7,d,mask)&&d.size()==15&&d[11]==0&&d[12]==4&&decode_delta(d,base,7,out,mask)&&out.fields[0].light_state==next.fields[0].light_state);
 // Reconstructed semantic validation, not just structural validation.
 next=base;next.fields[0].light_state[1]=0;assert(encode_delta(base,next,7,d,mask));d.back()=2;assert(!decode_delta(d,base,7,out,mask));
 next=base;next.fields[1].value=pack24(22,70,1);assert(encode_delta(base,next,7,d,mask));d.back()=101;assert(!decode_delta(d,base,7,out,mask));
 next=base;climate_set_state(next.fields[2],3,3,20.5,22,NAN);assert(encode_delta(base,next,7,d,mask));d.back()=1;assert(!decode_delta(d,base,7,out,mask));
 next=base;next.fields[2].climate_state={255};assert(encode_delta(base,next,7,d,mask)&&decode_delta(d,base,7,out,mask)&&std::isnan(out.fields[2].value));assert(encode_delta(out,base,8,d,mask)&&decode_delta(d,out,8,next,mask)&&state_equal(next.fields[2],base.fields[2]));
 next=base;next.fields[1].value=NAN;assert(encode_delta(base,next,7,d,mask)&&decode_delta(d,base,7,out,mask));assert(out.fields[1].value==pack24(255,255,0));assert(!encode_delta(out,next,8,d,mask));
 // All 1023 valid Light flag masks (values are nonzero only if present).
 for(unsigned flags=1;flags<=1023;++flags){Control c;c.target={1,2,3,4,5,6};c.epoch=1;c.op=Operation::SetLight;c.schema=1;c.light.flags=flags;c.light.on=flags&1?1:0;c.light.mode=flags&128?35:0;c.light.transition=flags&32?1500:0;for(size_t i=0;i<9;++i){unsigned bit=std::array<unsigned,9>{1,2,2,2,3,4,6,8,9}[i];if(flags&(1u<<bit))c.light.v[i]=i==5?300:.25f;}
 auto b=encode_control(c);Control r;assert(!b.empty()&&decode_control(b,r)&&r.light.flags==flags&&r.light.v==c.light.v&&r.light.on==c.light.on&&r.light.mode==c.light.mode&&r.light.transition==c.light.transition);assert(b[0]==3);for(size_t n=0;n<b.size();++n)assert(!decode_control(Bytes(b.begin(),b.begin()+n),r));b.push_back(0);assert(!decode_control(b,r));b.pop_back();b[0]=1;assert(!decode_control(b,r));}
 unsigned climates=0;for(unsigned flags=1;flags<=15;++flags){Control c;c.epoch=1;c.op=Operation::SetClimate;c.schema=1;c.climate.flags=flags;c.climate.mode=flags&1?3:0;for(unsigned i=0;i<3;++i)if(flags&(2u<<i))c.climate.temps[i]=20+i;if(!basic_climate_command(c.climate)){assert(encode_control(c).empty());continue;}auto b=encode_control(c);Control r;assert(decode_control(b,r)&&r.climate.flags==flags&&r.climate.temps==c.climate.temps&&r.climate.mode==c.climate.mode);++climates;for(size_t n=0;n<b.size();++n)assert(!decode_control(Bytes(b.begin(),b.begin()+n),r));b[0]=1;assert(!decode_control(b,r));}
 // Random inputs cannot mutate output on failure or escape bounds.
 std::mt19937 rng(13);for(unsigned i=0;i<20000;++i){Bytes b(11+rng()%45);for(auto &v:b)v=uint8_t(rng());b[0]=0;b[1]=250;uint32_t fp=schema_fingerprint(base);for(unsigned j=0;j<4;++j){b[2+j]=uint8_t(fp>>(8*j));b[6+j]=uint8_t(7u>>(8*j));}Snapshot out2=base;uint32_t m=99;if(!decode_delta(b,base,7,out2,m))assert(m==99);else{Bytes full;assert(encode_values(out2,full));}}
 std::cout<<"PASS: exhaustive property bitmaps (2047 Light, 7 Cover, 31 Climate, 1023 Light command, 15 Climate command), atomic multi-byte properties, exact merge and truncation\n";
 std::cout<<"PASS: validated composite delta reconstruction, unavailable/recovery, legacy marker rejection, 20000 fuzz cases\n";
 std::cout<<"PASS: sparse command round trips (1023 Light, "<<climates<<" Climate), truncation, absent values, old marker rejection\n";
 const Phy phy{868300,125,9,5,8};std::cout<<"BENCHMARK SF9 BW125 (data only; raw payload incl delta header, RF airtime incl overhead)\n";
 for(size_t i=0;i<3;++i){next=base;if(i==0)next.fields[0].light_state[2]=200;else if(i==1)next.fields[1].value=pack24(22,70,1);else climate_set_state(next.fields[2],3,4,21.5,22,NAN);assert(encode_delta(base,next,7,d,mask));const size_t old=11+std::array<size_t,3>{12,3,14}[i];std::cout<<std::array<const char*,3>{"Light brightness","Cover position","Climate current temperature"}[i]<<": "<<old<<" -> "<<d.size()<<" B; "<<snapshot_airtime(old,phy)<<" -> "<<snapshot_airtime(d.size(),phy)<<" ms\n";}
 Control cmd;cmd.target={1,2,3,4,5,6};cmd.epoch=1;cmd.schema=1;cmd.op=Operation::SetLight;
 auto report=[&](const char *name,size_t old){auto raw=encode_control(cmd);Control parsed;assert(decode_control(raw,parsed));std::cout<<name<<": "<<old<<" -> "<<raw.size()<<" B; "<<snapshot_airtime(old,phy)<<" -> "<<snapshot_airtime(raw.size(),phy)<<" ms\n";};
 cmd.light.flags=1;cmd.light.on=1;report("Light ON/OFF command",74);
 cmd.light={};cmd.light.flags=2;cmd.light.v[0]=.5f;report("Light brightness command",74);
 cmd.light.flags=1|2|4|32;cmd.light.on=1;cmd.light.v[1]=1;cmd.light.v[2]=.25f;cmd.light.transition=2000;report("Light ON+RGB+brightness+transition command",74);
 cmd.op=Operation::SetClimate;cmd.climate.flags=1;cmd.climate.mode=3;report("Climate mode command",42);
 cmd.climate={};cmd.climate.flags=2;cmd.climate.temps[0]=22;report("Climate target command",42);
 cmd.climate.flags=3;cmd.climate.mode=3;report("Climate mode+target command",42);

}
