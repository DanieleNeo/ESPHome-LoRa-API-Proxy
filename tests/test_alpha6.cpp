#include "../components/lora_api_wire/delta.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
int main(){
 Snapshot base{"node","Node",{}};base.extended=true;
 for(unsigned i=0;i<32;++i)base.fields.push_back({"s"+std::to_string(i),"Sensor","","",2,float(i)});
 base.fields[1].kind=EntityKind::Binary;base.fields[1].value=0;
 base.fields[2].kind=EntityKind::Text;base.fields[2].text_valid=true;base.fields[2].text="old";
 base.fields[3].kind=EntityKind::Button;
 auto current=base;current.fields[0].value=NAN;current.fields[1].value=1;current.fields[2].text="new";current.fields[31].value=99;
 Bytes raw,full;uint32_t mask=0;assert(encode_delta(base,current,42,raw,mask)&&mask==0x80000007u&&is_delta(raw));
 assert(encode_values(current,full)&&raw.size()<full.size());Snapshot decoded;uint32_t bits=0;
 assert(decode_delta(raw,base,42,decoded,bits)&&bits==mask);
 for(size_t i=0;i<32;++i)assert(state_equal(current.fields[i],decoded.fields[i]));
 assert(!decode_delta(raw,base,41,decoded,bits));auto wrong=base;wrong.fields[0].name="Different";assert(!decode_delta(raw,wrong,42,decoded,bits));
 for(size_t i=0;i<raw.size();++i)assert(!decode_delta(Bytes(raw.begin(),raw.begin()+i),base,42,decoded,bits));
 auto malformed=raw;malformed.push_back(0);assert(!decode_delta(malformed,base,42,decoded,bits));malformed=raw;malformed[10]|=8;assert(!decode_delta(malformed,base,42,decoded,bits));
 assert(!encode_delta(base,base,42,raw,mask));assert(!encode_delta(base,current,0,raw,mask));
 current.fields[2].text_valid=false;assert(encode_delta(base,current,43,raw,mask)&&decode_delta(raw,base,43,decoded,bits)&&!decoded.fields[2].text_valid);
 auto small=base;small.fields.resize(2);auto changed=small;changed.fields[1].value=1;assert(encode_delta(small,changed,3,raw,mask));raw[10]|=128;assert(!decode_delta(raw,small,3,decoded,bits));
 small.extended=false;assert(!encode_delta(small,changed,3,raw,mask));
 Snapshot legacy{"a","A",{{"s","S","","",0,1}}};bool modern=false;assert(encode_modern(legacy,raw)&&!is_delta(raw)&&decode_snapshot(raw,decoded,modern));
 std::cout<<"PASS: delta typed values, bit 31, invalid state, exact baseline and schema, malformed/truncated masks, no-op rejection and one-character legacy hostname\n";
}
