#pragma once
#include "wire.h"
namespace esphome::lora_api_wire {
// v2 control frames use distinct direction-specific keys. The legacy data frame remains v1.
constexpr uint8_t CONTROL_VERSION=2;
constexpr uint8_t MODERN_SNAPSHOT=0;  // impossible first byte for a valid v1 snapshot
constexpr uint32_t MIN_INTERVAL=60, MAX_INTERVAL=600, DEFAULT_INTERVAL=180;
enum class Operation:uint8_t { None=0, Power=1, Interval=2, Snapshot=3 };
struct Control { Mac target{}; uint32_t epoch=0, sequence=0; Operation op=Operation::None; int32_t value=0; };
struct Receipt { Mac target{}; uint32_t epoch=0, sequence=0; uint8_t status=0; int8_t power=10; uint32_t interval=180; float rssi=NAN,snr=NAN; };
inline bool valid_operation(Operation op,int32_t value){
 switch(op){case Operation::None:case Operation::Snapshot:return value==0;case Operation::Power:return value>=-3&&value<=10;case Operation::Interval:return value>=int32_t(MIN_INTERVAL)&&value<=int32_t(MAX_INTERVAL);default:return false;}
}
inline void put_float(Bytes &b,float f){uint32_t x;std::memcpy(&x,&f,4);put32(b,x);}
inline float get_float(const uint8_t *p){uint32_t x=get32(p);float f;std::memcpy(&f,&x,4);return f;}
inline Bytes encode_control(const Control &c){Bytes b{1};b.insert(b.end(),c.target.begin(),c.target.end());put32(b,c.epoch);put32(b,c.sequence);b.push_back(uint8_t(c.op));put32(b,uint32_t(c.value));return b;}
inline bool decode_control(const Bytes &b,Control &c){if(b.size()!=20||b[0]!=1)return false;std::copy_n(b.begin()+1,6,c.target.begin());c.epoch=get32(b.data()+7);c.sequence=get32(b.data()+11);c.op=Operation(b[15]);uint32_t raw=get32(b.data()+16);std::memcpy(&c.value,&raw,4);return c.epoch&&c.sequence&&valid_operation(c.op,c.value);}
inline Bytes encode_receipt(const Receipt &r){Bytes b{2};b.insert(b.end(),r.target.begin(),r.target.end());put32(b,r.epoch);put32(b,r.sequence);b.push_back(r.status);b.push_back(uint8_t(r.power));put32(b,r.interval);put_float(b,r.rssi);put_float(b,r.snr);return b;}
inline bool decode_receipt(const Bytes &b,Receipt &r){if(b.size()!=29||b[0]!=2)return false;std::copy_n(b.begin()+1,6,r.target.begin());r.epoch=get32(b.data()+7);r.sequence=get32(b.data()+11);r.status=b[15];r.power=int8_t(b[16]);r.interval=get32(b.data()+17);r.rssi=get_float(b.data()+21);r.snr=get_float(b.data()+25);return r.epoch&&r.sequence&&r.status<=1&&valid_operation(Operation::Power,r.power)&&r.interval>=MIN_INTERVAL&&r.interval<=MAX_INTERVAL;}
inline bool encode_modern(const Snapshot &s,Bytes &b){if(!encode(s,b)||b.size()>=CHUNK*MAX_CHUNKS)return false;b.insert(b.begin(),MODERN_SNAPSHOT);return true;}
inline bool decode_snapshot(const Bytes &b,Snapshot &s,bool &modern){modern=!b.empty()&&b[0]==MODERN_SNAPSHOT;if(!modern)return decode(b,s);return decode(Bytes(b.begin()+1,b.end()),s);}
// A compact update carries the descriptor fingerprint and ordered values only.
inline uint32_t schema_fingerprint(Snapshot s){for(auto &f:s.fields)f.value=0;Bytes b;if(!encode(s,b))return 0;uint32_t h=2166136261u;for(auto v:b){h^=v;h*=16777619u;}return h;}
inline bool is_compact(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==0;}
inline bool encode_values(const Snapshot &s,Bytes &b){auto h=schema_fingerprint(s);if(!h)return false;b={0,0};put32(b,h);b.push_back(uint8_t(s.fields.size()));for(auto &f:s.fields)put_float(b,f.value);return true;}
inline bool decode_values(const Bytes &b,const Snapshot &descriptor,Snapshot &out){if(!is_compact(b)||b.size()<7||b[6]!=descriptor.fields.size()||b.size()!=7+4*descriptor.fields.size()||get32(b.data()+2)!=schema_fingerprint(descriptor))return false;out=descriptor;for(size_t i=0;i<out.fields.size();++i){float f=get_float(b.data()+7+i*4);out.fields[i].value=std::isfinite(f)?f:NAN;}return true;}
inline bool same_message(const Header &a,const Header &b){return a.mac==b.mac&&a.boot==b.boot&&a.seq==b.seq;}
// Conservative rolling-hour duty budget for the fixed 868.3 MHz SF7 BW125 CR4/5 profile.
// A reboot clears this RAM ledger; repeated deliberate reboots must not be used to bypass it.
inline uint32_t airtime_ms(size_t length){const int num=int(8*length)+16;return uint32_t(std::ceil((12.25+8+5*std::ceil(double(num)/28))*1.024))+10;}
struct AirtimeBudget {
 struct Entry{uint32_t at=0,ms=0;};std::array<Entry,256> entries{};size_t head=0,count=0;uint32_t used=0;
 bool reserve(uint32_t now,size_t length){while(count&&uint32_t(now-entries[head].at)>=3600000u){used-=entries[head].ms;head=(head+1)%entries.size();--count;}auto cost=airtime_ms(length);if(count==entries.size()||used+cost>36000u)return false;entries[(head+count)%entries.size()]={now,cost};++count;used+=cost;return true;}
};
// A response is valid only for the current snapshot; repeated responses must not execute twice.
struct ResponseGuard { Header last{};bool seen=false;
 enum class Decision { Reject, Duplicate, New };
 Decision check(const Header &h,const Control &c,const Mac &local,uint32_t boot,uint32_t seq){if(c.target!=local||c.epoch!=boot||c.sequence!=seq)return Decision::Reject;if(seen){if(h.mac!=last.mac||h.boot<last.boot||(h.boot==last.boot&&h.seq<last.seq))return Decision::Reject;if(same_message(h,last))return Decision::Duplicate;}last=h;seen=true;return Decision::New;}
};
}
