#pragma once
#include "wire.h"
#include "channel.h"
namespace esphome::lora_api_wire {
// v2 control frames use distinct direction-specific keys. The legacy data frame remains v1.
constexpr uint8_t CONTROL_VERSION=2;
constexpr uint8_t MODERN_SNAPSHOT=0;  // impossible first byte for a valid v1 snapshot
constexpr uint32_t MIN_INTERVAL=60, MAX_INTERVAL=600, DEFAULT_INTERVAL=180;
enum class Operation:uint8_t { None=0, Power=1, Interval=2, Snapshot=3, Ping=4, Frequency=5, ChannelPrepare=6, ChannelCommit=7, ChannelVerify=8, ChannelFinalize=9, ProfilePrepare=10, ProfileCommit=11, ProfileVerify=12, ProfileFinalize=13, AirtimeOverride=14 };
// The value binds every phase to the same transaction and channel. No wall clock is required.
inline int32_t channel_token(uint32_t id,uint32_t khz){for(unsigned i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==khz&&id&&id<=0x07ffffffu)return int32_t((id<<4)|i);return 0;}
inline uint32_t token_channel(int32_t value){uint32_t v=uint32_t(value);return value>0&&(v>>4)&&((v&15)<OPERATING_CHANNELS.size())?OPERATING_CHANNELS[v&15]:0;}
inline int32_t profile_token(uint32_t id,const Phy &p){return id&&id<=32767&&phy_code(p)?int32_t((id<<15)|phy_code(p)):0;}
inline Phy operation_phy(Operation op,int32_t value){Phy p;if(op>=Operation::ProfilePrepare&&op<=Operation::ProfileFinalize){if(value<=0||!(uint32_t(value)>>15)||!decode_phy(uint32_t(value)&0x7fff,p))p.khz=0;}else p.khz=token_channel(value);return p;}
constexpr uint32_t CHANNEL_PHASE_MS=30000, CHANNEL_PREPARE_LEASE_MS=90000, CHANNEL_TRIAL_LEASE_MS=120000;
struct Control { Mac target{}; uint32_t epoch=0, sequence=0; Operation op=Operation::None; int32_t value=0; };
struct Receipt { Mac target{}; uint32_t epoch=0, sequence=0; uint8_t status=0; int8_t power=10; uint32_t interval=180; float rssi=NAN,snr=NAN; bool immediate=false; int8_t max_power=10; uint8_t hardware_max=10,profile=0; bool airtime=false,lab_override_allowed=false,lab_override_active=false; uint32_t airtime_used=0,airtime_limit=0,airtime_wait=0; };
inline bool valid_operation(Operation op,int32_t value){
 switch(op){case Operation::None:case Operation::Snapshot:case Operation::Ping:return value==0;case Operation::Power:return value>=-3&&value<=22;case Operation::Frequency:return value>0&&operating_channel(uint32_t(value));case Operation::ChannelPrepare:case Operation::ChannelCommit:case Operation::ChannelVerify:case Operation::ChannelFinalize:return token_channel(value)!=0;case Operation::ProfilePrepare:case Operation::ProfileCommit:case Operation::ProfileVerify:case Operation::ProfileFinalize:return operation_phy(op,value).valid();case Operation::AirtimeOverride:return value==0||value==1;case Operation::Interval:return value>=int32_t(MIN_INTERVAL)&&value<=int32_t(MAX_INTERVAL);default:return false;}
}
inline void put_float(Bytes &b,float f){uint32_t x;std::memcpy(&x,&f,4);put32(b,x);}
inline float get_float(const uint8_t *p){uint32_t x=get32(p);float f;std::memcpy(&f,&x,4);return f;}
inline Bytes encode_control(const Control &c){Bytes b{1};b.insert(b.end(),c.target.begin(),c.target.end());put32(b,c.epoch);put32(b,c.sequence);b.push_back(uint8_t(c.op));put32(b,uint32_t(c.value));return b;}
inline bool decode_control(const Bytes &b,Control &c){if(b.size()!=20||b[0]!=1)return false;std::copy_n(b.begin()+1,6,c.target.begin());c.epoch=get32(b.data()+7);c.sequence=get32(b.data()+11);c.op=Operation(b[15]);uint32_t raw=get32(b.data()+16);std::memcpy(&c.value,&raw,4);return c.epoch&&(c.sequence||c.op!=Operation::None)&&valid_operation(c.op,c.value);}
inline Bytes encode_receipt(const Receipt &r){Bytes b{2};b.insert(b.end(),r.target.begin(),r.target.end());put32(b,r.epoch);put32(b,r.sequence);b.push_back(r.status);b.push_back(uint8_t(r.power));put32(b,r.interval);put_float(b,r.rssi);put_float(b,r.snr);if(r.immediate){b.push_back(2);b.push_back(uint8_t(r.max_power));b.push_back(r.hardware_max);b.push_back(r.profile);if(r.airtime){b.push_back(uint8_t(r.lab_override_allowed)|(uint8_t(r.lab_override_active)<<1));put32(b,r.airtime_used);put32(b,r.airtime_limit);put32(b,r.airtime_wait);}}return b;}
inline bool decode_receipt(const Bytes &b,Receipt &r){if((b.size()!=29&&b.size()!=33&&b.size()!=46)||b[0]!=2)return false;r.immediate=b.size()>=33;r.airtime=b.size()==46;r.lab_override_allowed=r.lab_override_active=false;r.airtime_used=r.airtime_limit=r.airtime_wait=0;r.max_power=r.immediate?int8_t(b[30]):10;r.hardware_max=r.immediate?b[31]:10;r.profile=r.immediate?b[32]:0;if(r.immediate&&(b[29]!=2||r.max_power<-3||r.max_power>22||r.hardware_max>22||r.max_power>r.hardware_max||r.profile>2))return false;std::copy_n(b.begin()+1,6,r.target.begin());r.epoch=get32(b.data()+7);r.sequence=get32(b.data()+11);r.status=b[15];r.power=int8_t(b[16]);r.interval=get32(b.data()+17);r.rssi=get_float(b.data()+21);r.snr=get_float(b.data()+25);if(r.airtime){auto flags=b[33];r.lab_override_allowed=flags&1;r.lab_override_active=flags&2;r.airtime_used=get32(b.data()+34);r.airtime_limit=get32(b.data()+38);r.airtime_wait=get32(b.data()+42);if(flags>3||(r.lab_override_allowed&&r.profile!=2)||(r.lab_override_active&&!r.lab_override_allowed)||r.airtime_used>3600000||r.airtime_limit>3600000||r.airtime_wait>3604)return false;}return r.epoch&&r.sequence&&r.status<=1&&valid_operation(Operation::Power,r.power)&&r.power<=r.max_power&&r.interval>=MIN_INTERVAL&&r.interval<=MAX_INTERVAL;}
inline bool encode_modern(const Snapshot &s,Bytes &b){if(!encode(s,b)||b.size()>=CHUNK*MAX_CHUNKS)return false;b.insert(b.begin(),MODERN_SNAPSHOT);return true;}
inline bool decode_snapshot(const Bytes &b,Snapshot &s,bool &modern){modern=!b.empty()&&b[0]==MODERN_SNAPSHOT;if(!modern)return decode(b,s);return decode(Bytes(b.begin()+1,b.end()),s);}
// A compact update carries the descriptor fingerprint and ordered values only.
inline uint32_t schema_fingerprint(Snapshot s){for(auto &f:s.fields)f.value=0;Bytes b;if(!encode(s,b))return 0;uint32_t h=2166136261u;for(auto v:b){h^=v;h*=16777619u;}return h;}
inline bool is_compact(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==0;}
inline bool encode_values(const Snapshot &s,Bytes &b){auto h=schema_fingerprint(s);if(!h)return false;b={0,0};put32(b,h);b.push_back(uint8_t(s.fields.size()));for(auto &f:s.fields)put_float(b,f.value);return true;}
inline bool decode_values(const Bytes &b,const Snapshot &descriptor,Snapshot &out){if(!is_compact(b)||b.size()<7||b[6]!=descriptor.fields.size()||b.size()!=7+4*descriptor.fields.size()||get32(b.data()+2)!=schema_fingerprint(descriptor))return false;out=descriptor;for(size_t i=0;i<out.fields.size();++i){float f=get_float(b.data()+7+i*4);out.fields[i].value=std::isfinite(f)?f:NAN;}return true;}
inline bool same_message(const Header &a,const Header &b){return a.mac==b.mac&&a.boot==b.boot&&a.seq==b.seq;}
// Small deterministic jitter spreads retries between independently timed peers.
// This is not a cryptographic random source and does not change packet identity.
inline uint32_t retry_jitter(const Mac &mac,uint32_t epoch,uint32_t seq,unsigned attempt){
 uint32_t h=2166136261u;for(auto v:mac){h^=v;h*=16777619u;}
 h=(h^epoch)*16777619u;h=(h^seq)*16777619u;h=(h^attempt)*16777619u;return h%251u;
}
// Conservative rolling-hour duty budget for the currently tuned PHY.
// DurableAirtimeBudget checkpoints a conservative ceiling for this RAM ledger.
inline uint32_t airtime_ms(size_t length){return phy_airtime_ms(length);}
struct AirtimeBudget {
 // Aggregate into one-minute buckets. Four seconds of guard cover the worst
 // qualified transmission after reservation, including before a PHY change.
 struct Entry{uint32_t first=0,last=0,ms=0;};
 Phy phy{};
 std::array<Entry,62> entries{};size_t head=0,count=0;uint32_t used=0,limit_ms=36000;
 void expire(uint32_t now){while(count&&uint32_t(now-entries[head].last)>=3604000u){used-=entries[head].ms;head=(head+1)%entries.size();--count;}}
 bool reserve(uint32_t now,size_t length){return reserve_with_limit(now,length,limit_ms);}
 bool reserve_with_limit(uint32_t now,size_t length,uint32_t ceiling){
  expire(now);
  const auto cost=phy_airtime_ms(length,phy);
  if(used+cost>ceiling)return false;
  if(count){auto &tail=entries[(head+count-1)%entries.size()];if(uint32_t(now-tail.first)<60000u){tail.last=now;tail.ms+=cost;used+=cost;return true;}}
  if(count==entries.size())return false;
  entries[(head+count)%entries.size()]={now,now,cost};++count;used+=cost;return true;
 }
};
// An ACK belongs to a snapshot; standalone commands instead bind to the current node boot epoch.
// Track independent sequence high-water marks because an ACK can overtake a retrying command.
// Both streams share the authenticated gateway identity and epoch. A new gateway epoch retires both.
struct SessionGuard {
 Header last[2]{}; bool seen[2]={false,false}; Mac peer{}; uint32_t epoch=0;
 enum class Decision { Reject, Duplicate, New };
 Decision check(const Header &h,const Control &c,const Mac &local,uint32_t boot,uint32_t seq){
  if(c.target!=local||c.epoch!=boot||(c.sequence&&c.sequence!=seq)||(!c.sequence&&c.op==Operation::None))return Decision::Reject;
  if(epoch&&(h.mac!=peer||h.boot<epoch))return Decision::Reject;
  if(h.boot>epoch&&!c.sequence)return Decision::Reject;
  if(h.boot>epoch){peer=h.mac;epoch=h.boot;seen[0]=seen[1]=false;}
  unsigned i=c.sequence?0:1;
  if(seen[i]){if(h.seq<last[i].seq)return Decision::Reject;if(h.seq==last[i].seq)return Decision::Duplicate;}
  seen[i]=true;last[i]=h;return Decision::New;
 }
};
// Legacy snapshot-only guard retained for host regression tests and protocol documentation.
struct ResponseGuard { Header last{};bool seen=false;
 enum class Decision { Reject, Duplicate, New };
 Decision check(const Header &h,const Control &c,const Mac &local,uint32_t boot,uint32_t seq){if(c.target!=local||c.epoch!=boot||c.sequence!=seq)return Decision::Reject;if(seen){if(h.mac!=last.mac||h.boot<last.boot||(h.boot==last.boot&&h.seq<last.seq))return Decision::Reject;if(same_message(h,last))return Decision::Duplicate;}last=h;seen=true;return Decision::New;}
};
}
