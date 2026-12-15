#pragma once
#include "property_schema.h"
#include "channel.h"
namespace esphome::lora_api_wire {
// v2 control frames use distinct direction-specific keys. The legacy data frame remains v1.
constexpr uint8_t CONTROL_VERSION=2;
constexpr uint8_t MODERN_SNAPSHOT=0;  // impossible first byte for a valid v1 snapshot
constexpr uint32_t MIN_INTERVAL=60, MAX_INTERVAL=600, DEFAULT_INTERVAL=180;
// The value binds every phase to the same transaction and channel. No wall clock is required.
inline int32_t channel_token(uint32_t id,uint32_t khz){for(unsigned i=0;i<OPERATING_CHANNELS.size();++i)if(OPERATING_CHANNELS[i]==khz&&id&&id<=0x07ffffffu)return int32_t((id<<4)|i);return 0;}
inline uint32_t token_channel(int32_t value){uint32_t v=uint32_t(value);return value>0&&(v>>4)&&((v&15)<OPERATING_CHANNELS.size())?OPERATING_CHANNELS[v&15]:0;}
inline int32_t profile_token(uint32_t id,const Phy &p){const auto code=phy_code(p);if(!id||!code)return 0;if(code&WIDE_PHY){if(id>1023)return 0;uint32_t raw=0x80000000u|(id<<21)|(code&(WIDE_PHY-1));int32_t token;std::memcpy(&token,&raw,4);return token;}if(code&EXT_PHY)return id<=4095?int32_t(0x40000000u|(id<<18)|(code&(EXT_PHY-1))):0;return id<=32767?int32_t((id<<15)|code):0;}
inline Phy operation_phy(Operation op,int32_t value){Phy p;if(op>=Operation::ProfilePrepare&&op<=Operation::ProfileFinalize){const uint32_t v=uint32_t(value);if(v&0x80000000u){if(!((v>>21)&1023u)||!decode_phy(WIDE_PHY|(v&(WIDE_PHY-1)),p))p.khz=0;}else if(value<=0)p.khz=0;else if(v&0x40000000u){if(!((v>>18)&4095u)||!decode_phy(EXT_PHY|(v&(EXT_PHY-1)),p))p.khz=0;}else if(!(v>>15)||!decode_phy(v&0x7fff,p))p.khz=0;}else p.khz=token_channel(value);return p;}
constexpr uint32_t CHANNEL_PHASE_MS=30000, CHANNEL_PREPARE_LEASE_MS=90000, CHANNEL_TRIAL_LEASE_MS=120000;
struct LightCommand {
 uint32_t flags=0; // bit 0 state, 1 brightness, 2 RGB, 3 white, 4 CT, 5 transition, 6 color brightness, 7 mode, 8 cold white, 9 warm white
 uint8_t on=0,mode=0; uint32_t transition=0;
 std::array<float,9> v{}; // brightness,R,G,B,white,CT,color brightness,cold,warm
};
struct ClimateCommand {uint8_t flags=0,mode=0;std::array<float,3> temps{};};
struct Control { Mac target{}; uint32_t epoch=0, sequence=0; Operation op=Operation::None; int32_t value=0; uint32_t schema=0; float argument=0; LightCommand light{}; ClimateCommand climate{}; };
struct Receipt { Mac target{}; uint32_t epoch=0, sequence=0; uint8_t status=0; int8_t power=10; uint32_t interval=180; float rssi=NAN,snr=NAN; bool immediate=false; int8_t max_power=10; uint8_t hardware_max=10,profile=0; bool airtime=false,lab_override_allowed=false,lab_override_active=false; uint32_t airtime_used=0,airtime_limit=0,airtime_wait=0; bool power_trial_capable=false,power_trial_active=false; bool passive_capable=false,passive_report=false; std::array<uint8_t,40> passive_bins{}; };
inline bool actuator_operation(Operation op){return command_schema(op)!=nullptr;}
inline bool valid_operation(Operation op,int32_t value){
 if(actuator_operation(op))return value>=0&&value<int32_t(MAX_ENTITIES);
 switch(op){case Operation::None:case Operation::Snapshot:case Operation::Ping:case Operation::PassiveSurvey:return value==0;case Operation::Power:case Operation::PowerTrial:return value>=-3&&value<=22;case Operation::Frequency:return value>0&&operating_channel(uint32_t(value));case Operation::ChannelPrepare:case Operation::ChannelCommit:case Operation::ChannelVerify:case Operation::ChannelFinalize:return token_channel(value)!=0;case Operation::ProfilePrepare:case Operation::ProfileCommit:case Operation::ProfileVerify:case Operation::ProfileFinalize:return operation_phy(op,value).wire_valid();case Operation::AirtimeOverride:return value==0||value==1;case Operation::Interval:return value>=int32_t(MIN_INTERVAL)&&value<=int32_t(MAX_INTERVAL);default:return false;}
}
inline void put_float(Bytes &b,float f){uint32_t x;std::memcpy(&x,&f,4);put32(b,x);}
inline float get_float(const uint8_t *p){uint32_t x=get32(p);float f;std::memcpy(&f,&x,4);return f;}
inline bool known_light_mode(uint8_t m){return m==1||m==3||m==7||m==11||m==19||m==35||m==39||m==47||m==51;}
inline bool basic_light_command(const LightCommand &l){
 if(!l.flags||(l.flags&~1023u)||l.on>1||((l.flags&128)&&!known_light_mode(l.mode))||l.transition>3600000u)return false;
 for(size_t i=0;i<l.v.size();++i)if(!std::isfinite(l.v[i])||l.v[i]<0||(i==5?l.v[i]>65535:l.v[i]>1))return false;
 return true;
}
inline bool put_light_command(Bytes &b,const LightCommand &l){
 if(!basic_light_command(l))return false;
 Bytes v{l.on};put_float(v,l.v[0]);for(size_t i=1;i<=5;++i)put_float(v,l.v[i]);put32(v,l.transition);put_float(v,l.v[6]);v.push_back(l.mode);put_float(v,l.v[7]);put_float(v,l.v[8]);
 return put_selected_properties(LIGHT_COMMAND_PROPERTIES,uint16_t(l.flags),v,b);
}
inline bool get_light_command(const Bytes &b,LightCommand &l){
 size_t p=28;Bytes v;uint16_t mask=0;if(!get_selected_properties(LIGHT_COMMAND_PROPERTIES,b,p,Bytes(LIGHT_COMMAND_PROPERTIES.size(),0),v,mask)||p!=b.size())return false;
 LightCommand x;x.flags=mask;x.on=v[0];for(size_t i=0;i<=5;++i)x.v[i]=get_float(v.data()+1+i*4);x.transition=get32(v.data()+25);x.v[6]=get_float(v.data()+29);x.mode=v[33];x.v[7]=get_float(v.data()+34);x.v[8]=get_float(v.data()+38);
 if(!basic_light_command(x))return false;
 l=x;return true;
}
// Cover traits: assumed, position, tilt, stop, toggle, stop_tilt.
constexpr uint8_t COVER_ASSUMED=1,COVER_POSITION=2,COVER_TILT=4,COVER_STOP=8,COVER_TOGGLE=16,COVER_STOP_TILT=32;
// Command flags: position, tilt, stop, toggle, stop_tilt. Values are percentages.
constexpr uint8_t CV_POSITION=1,CV_TILT=2,CV_STOP=4,CV_TOGGLE=8,CV_STOP_TILT=16;
inline bool unpack24(float value,uint8_t &a,uint8_t &b,uint8_t &c){if(!std::isfinite(value)||value<0||value>16777215||std::floor(value)!=value)return false;auto x=uint32_t(value);a=x&255;b=(x>>8)&255;c=x>>16;return true;}
inline float pack24(uint8_t a,uint8_t b,uint8_t c){return float(uint32_t(a)|(uint32_t(b)<<8)|(uint32_t(c)<<16));}
inline uint8_t cover_percent(float v){return std::isfinite(v)&&v>=0&&v<=1?uint8_t(std::lround(v*100)):255;}
inline bool cover_command(float value,uint8_t &flags,uint8_t &pos,uint8_t &tilt){
 if(!unpack24(value,flags,pos,tilt)||!flags||(flags&~31)||pos>100||tilt>100||(!(flags&CV_POSITION)&&pos)||(!(flags&CV_TILT)&&tilt))return false;
 if(flags&(CV_STOP|CV_STOP_TILT))return !(flags&~(CV_STOP|CV_STOP_TILT));
 return !(flags&CV_TOGGLE)||flags==CV_TOGGLE;
}
inline bool cover_stop(float value){uint8_t f,p,t;return cover_command(value,f,p,t)&&(f&(CV_STOP|CV_STOP_TILT));}
inline bool cover_allowed(uint8_t traits,float value){uint8_t f,p,t;if(traits&~63||!cover_command(value,f,p,t))return false;
 return (!(f&CV_POSITION)||(traits&COVER_POSITION)||p==0||p==100)&&(!(f&CV_TILT)||(traits&COVER_TILT))&&(!(f&CV_STOP)||(traits&COVER_STOP))&&(!(f&CV_TOGGLE)||(traits&COVER_TOGGLE))&&(!(f&CV_STOP_TILT)||(traits&COVER_STOP_TILT));}
inline bool cover_state(float value,uint8_t &pos,uint8_t &tilt,uint8_t &op){if(std::isnan(value)){pos=tilt=255;op=0;return true;}return unpack24(value,pos,tilt,op)&&(pos<=100||pos==255)&&(tilt<=100||tilt==255)&&op<=2;}
inline bool valid_cover_command(float v){uint8_t f,p,t;return cover_command(v,f,p,t);}
// Additional actuator encodings share the common packed scalar helpers.
#include "additional_actuators.h"
// Climate: flags match the supported ESPHome feature bits; optional command fields are atomic.
constexpr uint8_t CL_CURRENT=1,CL_DUAL=2,CL_DUAL_REQUIRED=4,CL_ACTION=32;
constexpr uint8_t CL_MODE=1,CL_TARGET=2,CL_LOW=4,CL_HIGH=8;
inline bool basic_climate_command(const ClimateCommand &c){
 if(!c.flags||(c.flags&~15)||c.mode>6||(!(c.flags&CL_MODE)&&c.mode)||((c.flags&CL_TARGET)&&(c.flags&(CL_LOW|CL_HIGH))))return false;
 for(unsigned i=0;i<3;i++){if(!std::isfinite(c.temps[i])||(!(c.flags&(2u<<i))&&c.temps[i]!=0))return false;}
 return !((c.flags&CL_LOW)&&(c.flags&CL_HIGH)&&c.temps[1]>c.temps[2]);
}
inline bool put_climate_command(Bytes &b,const ClimateCommand &c){if(!basic_climate_command(c))return false;Bytes v{c.mode};for(float t:c.temps)put_float(v,t);return put_selected_properties(CLIMATE_COMMAND_PROPERTIES,c.flags,v,b);}
inline bool get_climate_command(const Bytes &b,ClimateCommand &c){size_t p=28;Bytes v;uint16_t mask=0;if(!get_selected_properties(CLIMATE_COMMAND_PROPERTIES,b,p,Bytes(CLIMATE_COMMAND_PROPERTIES.size(),0),v,mask)||p!=b.size())return false;ClimateCommand x;x.flags=uint8_t(mask);x.mode=v[0];for(unsigned i=0;i<3;i++)x.temps[i]=get_float(v.data()+1+i*4);if(!basic_climate_command(x))return false;c=x;return true;}
inline bool valid_climate_traits(const Field &f){return (f.climate_modes&1)&&!(f.climate_modes&128)&&!(f.climate_flags&~39)&&f.climate_unit<=2&&std::isfinite(f.minimum)&&std::isfinite(f.maximum)&&f.minimum<f.maximum&&std::isfinite(f.step)&&f.step>0&&std::isfinite(f.climate_current_step)&&f.climate_current_step>0;}
inline bool climate_allowed(const Field &f,const ClimateCommand &c){
 if(!valid_climate_traits(f)||!basic_climate_command(c)||((c.flags&CL_MODE)&&!(f.climate_modes&(1u<<c.mode))))return false;
 if((c.flags&CL_TARGET)&&(f.climate_flags&(CL_DUAL|CL_DUAL_REQUIRED)))return false;
 if((c.flags&(CL_LOW|CL_HIGH))&&!(f.climate_flags&(CL_DUAL|CL_DUAL_REQUIRED)))return false;
 if((c.flags&CL_MODE)&&c.mode==6&&(c.flags&14))return false;
 for(unsigned i=0;i<3;i++)if((c.flags&(2u<<i))&&(c.temps[i]<f.minimum||c.temps[i]>f.maximum))return false;
 return true;
}
inline void climate_set_state(Field &f,uint8_t mode,uint8_t action,float current,float target,float high){
 Bytes b{mode,action};for(float v:{current,target,high}){if(std::isfinite(v))put_float(b,v==0?0.0f:v);else put32(b,0x7fc00000u);}std::copy(b.begin(),b.end(),f.climate_state.begin());f.value=mode==255?NAN:float(mode);
}
inline bool valid_climate_state(const Field &f){const auto &s=f.climate_state;if(s[0]==255)return std::all_of(s.begin()+1,s.end(),[](auto v){return v==0;});if(s[0]>6||!(f.climate_modes&(1u<<s[0]))||s[1]>7||s[1]==1)return false;for(unsigned i=0;i<3;i++){auto bits=get32(s.data()+2+i*4);if(!std::isfinite(get_float(s.data()+2+i*4))&&bits!=0x7fc00000u)return false;}return true;}
// Composite command payload marker 3 replaces the alpha12 fixed layouts.
inline bool composite_command(Operation op){return op==Operation::SetLight||op==Operation::SetClimate;}
inline Bytes encode_control(const Control &c){Bytes b{uint8_t(composite_command(c.op)?3:1)};b.insert(b.end(),c.target.begin(),c.target.end());put32(b,c.epoch);put32(b,c.sequence);b.push_back(uint8_t(c.op));put32(b,uint32_t(c.value));if(actuator_operation(c.op)){put32(b,c.schema);put_float(b,c.argument);if(c.op==Operation::SetLight&&!put_light_command(b,c.light))return {};if(c.op==Operation::SetClimate&&!put_climate_command(b,c.climate))return {};}return b;}
inline bool decode_control(const Bytes &b,Control &out){
 if(b.size()<20||b.size()>72)return false;
 Control c;std::copy_n(b.begin()+1,6,c.target.begin());c.epoch=get32(b.data()+7);c.sequence=get32(b.data()+11);c.op=Operation(b[15]);uint32_t raw=get32(b.data()+16);std::memcpy(&c.value,&raw,4);
 const bool composite=composite_command(c.op);if(b[0]!=(composite?3:1))return false;
 if(actuator_operation(c.op)){if(b.size()<28||(!composite&&b.size()!=28)||c.sequence)return false;c.schema=get32(b.data()+20);c.argument=get_float(b.data()+24);if(!c.schema||!std::isfinite(c.argument))return false;if(c.op==Operation::SetLight&&(c.argument!=0||!get_light_command(b,c.light)))return false;if(c.op==Operation::SetClimate&&(c.argument!=0||!get_climate_command(b,c.climate)))return false;if(c.op==Operation::SetCover&&!valid_cover_command(c.argument))return false;if(c.op==Operation::SetFan){uint8_t m,f;uint16_t s;if(!fan_command(c.argument,m,f,s))return false;}if(c.op==Operation::SetLock&&!lock_allowed(3,c.argument))return false;if(c.op==Operation::SetValve&&!valve_allowed(7,c.argument))return false;}else if(b.size()!=20)return false;
 if(!c.epoch||(!c.sequence&&c.op==Operation::None)||(c.sequence&&c.op==Operation::PowerTrial)||!valid_operation(c.op,c.value))return false;
 out=c;return true;
}
inline Bytes encode_receipt(const Receipt &r){Bytes b{2};b.insert(b.end(),r.target.begin(),r.target.end());put32(b,r.epoch);put32(b,r.sequence);b.push_back(r.status);b.push_back(uint8_t(r.power));put32(b,r.interval);put_float(b,r.rssi);put_float(b,r.snr);if(r.immediate){b.push_back(2);b.push_back(uint8_t(r.max_power));b.push_back(r.hardware_max);b.push_back(r.profile);if(r.airtime){b.push_back(uint8_t(r.lab_override_allowed)|(uint8_t(r.lab_override_active)<<1)|(uint8_t(r.power_trial_capable)<<2)|(uint8_t(r.power_trial_active)<<3));put32(b,r.airtime_used);put32(b,r.airtime_limit);put32(b,r.airtime_wait);if(r.passive_capable){b.push_back(r.passive_report?3:1);if(r.passive_report)b.insert(b.end(),r.passive_bins.begin(),r.passive_bins.end());}}}return b;}
inline bool decode_receipt(const Bytes &b,Receipt &r){if((b.size()!=29&&b.size()!=33&&b.size()!=46&&b.size()!=47&&b.size()!=87)||b[0]!=2)return false;r.immediate=b.size()>=33;r.airtime=b.size()>=46;r.passive_capable=b.size()>46;r.passive_report=b.size()==87;r.passive_bins={};if(r.passive_capable){if(b[46]!=(r.passive_report?3:1))return false;if(r.passive_report){std::copy_n(b.begin()+47,40,r.passive_bins.begin());for(unsigned i=0;i<40;i+=4)if(r.passive_bins[i+1]>r.passive_bins[i]||r.passive_bins[i+1]>r.passive_bins[i+2]||r.passive_bins[i+3]>100)return false;}}r.power_trial_capable=r.power_trial_active=false;r.lab_override_allowed=r.lab_override_active=false;r.airtime_used=r.airtime_limit=r.airtime_wait=0;r.max_power=r.immediate?int8_t(b[30]):10;r.hardware_max=r.immediate?b[31]:10;r.profile=r.immediate?b[32]:0;if(r.immediate&&(b[29]!=2||r.max_power<-3||r.max_power>22||r.hardware_max>22||r.max_power>r.hardware_max||r.profile>2))return false;std::copy_n(b.begin()+1,6,r.target.begin());r.epoch=get32(b.data()+7);r.sequence=get32(b.data()+11);r.status=b[15];r.power=int8_t(b[16]);r.interval=get32(b.data()+17);r.rssi=get_float(b.data()+21);r.snr=get_float(b.data()+25);if(r.airtime){auto flags=b[33];r.lab_override_allowed=flags&1;r.lab_override_active=flags&2;r.power_trial_capable=flags&4;r.power_trial_active=flags&8;r.airtime_used=get32(b.data()+34);r.airtime_limit=get32(b.data()+38);r.airtime_wait=get32(b.data()+42);if(flags>15||(r.power_trial_active&&!r.power_trial_capable)||(r.lab_override_allowed&&r.profile!=2)||(r.lab_override_active&&!r.lab_override_allowed)||r.airtime_used>3600000||r.airtime_limit>3600000||r.airtime_wait>3604)return false;}return r.epoch&&r.sequence&&r.status<=1&&(!r.passive_report||r.status==0)&&valid_operation(Operation::Power,r.power)&&r.power<=r.max_power&&r.interval>=MIN_INTERVAL&&r.interval<=MAX_INTERVAL;}
// Numeric-only snapshots retain their historical wire bytes. A new marker after
// the existing modern prefix distinguishes typed descriptors from old name lengths.
constexpr uint8_t TYPED_DESCRIPTOR=255, EXTENDED_DESCRIPTOR=254;
inline bool typed(const Snapshot &s){for(const auto &f:s.fields)if(f.kind!=EntityKind::Numeric)return true;return false;}
inline bool valid_text(const std::string &s){
 if(s.size()>MAX_TEXT_BYTES)return false;
 for(size_t i=0;i<s.size();){uint8_t c=s[i++];if(!c)return false;if(c<128)continue;
  unsigned n;uint32_t v,min;if(c>=0xc2&&c<=0xdf){n=1;v=c&31;min=128;}else if(c>=0xe0&&c<=0xef){n=2;v=c&15;min=2048;}else if(c>=0xf0&&c<=0xf4){n=3;v=c&7;min=65536;}else return false;
  if(n>s.size()-i)return false;
  while(n--){uint8_t b=s[i++];if((b&0xc0)!=0x80)return false;v=(v<<6)|(b&63);}if(v<min||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return false;
 }return true;
}
inline bool valid_number_traits(float lo,float hi,float step){return std::isfinite(lo)&&std::isfinite(hi)&&std::isfinite(step)&&lo<=hi&&step>0;}
inline bool number_allowed(float v,float lo,float hi,float step){if(!valid_number_traits(lo,hi,step)||!std::isfinite(v)||v<lo||v>hi)return false;double index=(double(v)-lo)/step;return std::abs(index-std::round(index))<=0.0001;}
constexpr size_t MAX_SELECT_OPTIONS=32;
inline bool valid_options(const std::vector<std::string> &opts){
 if(opts.empty()||opts.size()>MAX_SELECT_OPTIONS)return false;
 for(auto it=opts.begin();it!=opts.end();++it){if(it->empty()||!valid_text(*it)||std::find(opts.begin(),it,*it)!=it)return false;}return true;
}
inline bool select_allowed(float v,size_t count){return std::isfinite(v)&&v>=0&&v<float(count)&&std::floor(v)==v;}
inline bool valid_light_traits(const Field &f){
 if(f.light_modes.empty()||f.light_modes.size()>9)return false;
 uint64_t seen=0;bool ct=false;for(auto m:f.light_modes){if(!known_light_mode(m)||(seen&(uint64_t(1)<<m)))return false;seen|=uint64_t(1)<<m;ct=ct||bool(m&8)||bool(m&16);}
 return !ct||(std::isfinite(f.minimum)&&std::isfinite(f.maximum)&&f.minimum>0&&f.maximum>=f.minimum&&f.maximum<=65535);
}
inline bool valid_light_state(const Field &f){const auto &s=f.light_state;return s[1]<=1&&((s[0]==0&&!s[1])||std::find(f.light_modes.begin(),f.light_modes.end(),s[0])!=f.light_modes.end());}
inline bool light_allowed(const Field &f,const LightCommand &l){
 if(!valid_light_traits(f)||!basic_light_command(l))return false;
 uint8_t needed=0;if(l.flags&2)needed|=2;if(l.flags&(4|64))needed|=32;if(l.flags&8)needed|=4;if(l.flags&16)needed|=8;if(l.flags&(256|512))needed|=16;
 if(l.flags&16){if(l.v[5]<f.minimum||l.v[5]>f.maximum)return false;}
 if(l.flags&128)return std::find(f.light_modes.begin(),f.light_modes.end(),l.mode)!=f.light_modes.end()&&(l.mode&needed)==needed;
 for(auto m:f.light_modes)if((m&needed)==needed)return true;
 return false;
}
inline bool put_typed_value(Bytes &b,const Field &f){
 const auto *schema=entity_schema(f.kind);if(!schema)return false;
 switch(schema->state){case StateEncoding::Float:put_float(b,f.value);return true;
 case StateEncoding::Option:if(std::isfinite(f.value)&&!select_allowed(f.value,f.options.size()))return false;b.push_back(std::isfinite(f.value)?uint8_t(f.value):255);return true;
 case StateEncoding::Light:if(!valid_light_state(f))return false;b.insert(b.end(),f.light_state.begin(),f.light_state.end());return true;
 case StateEncoding::Climate:if(!valid_climate_state(f))return false;b.insert(b.end(),f.climate_state.begin(),f.climate_state.end());return true;
 case StateEncoding::Cover:{uint8_t p,t,o;if(!cover_state(f.value,p,t,o))return false;b.insert(b.end(),{p,t,o});return true;}
 case StateEncoding::Fan:{uint8_t flags;uint16_t speed;if(!fan_state(f,flags,speed))return false;b.insert(b.end(),{flags,uint8_t(speed),uint8_t(speed>>8)});return true;}
 case StateEncoding::Lock:if(!std::isnan(f.value)&&!lock_state_valid(f.value))return false;b.push_back(std::isnan(f.value)?0:uint8_t(f.value));return true;
 case StateEncoding::Valve:{uint8_t pos,op;if(!valve_state(f.value,pos,op))return false;b.insert(b.end(),{pos,op});return true;}
 case StateEncoding::None:return true;
 case StateEncoding::Boolean:if(std::isfinite(f.value)&&f.value!=0&&f.value!=1)return false;b.push_back(std::isfinite(f.value)?uint8_t(f.value):2);return true;
 case StateEncoding::Text:if(!f.text_valid){b.push_back(255);return true;}return valid_text(f.text)&&putstr(b,f.text,MAX_TEXT_BYTES);
 default:return false;}
}
inline bool get_typed_value(const Bytes &b,size_t &p,Field &f){
 if(!entity_schema(f.kind))return false;
 if(!has_entity_state(f.kind))return true;
 if(p>=b.size())return false;
 const auto *schema=entity_schema(f.kind);if(!schema)return false;
 switch(schema->state){case StateEncoding::Float:if(b.size()-p<4)return false;f.value=get_float(b.data()+p);p+=4;if(!std::isfinite(f.value))f.value=NAN;return true;
 case StateEncoding::Option:{uint8_t v=b[p++];if(v!=255&&v>=f.options.size())return false;f.value=v==255?NAN:float(v);return true;}
 case StateEncoding::Light:if(b.size()-p<12)return false;std::copy_n(b.begin()+p,12,f.light_state.begin());p+=12;f.value=float(f.light_state[1]);return valid_light_state(f);
 case StateEncoding::Climate:if(b.size()-p<14)return false;std::copy_n(b.begin()+p,14,f.climate_state.begin());p+=14;f.value=f.climate_state[0]==255?NAN:float(f.climate_state[0]);return valid_climate_state(f);
 case StateEncoding::Cover:{if(b.size()-p<3)return false;uint8_t pos,tilt,op;f.value=pack24(b[p],b[p+1],b[p+2]);p+=3;return cover_state(f.value,pos,tilt,op);}
 case StateEncoding::Fan:{if(b.size()-p<3)return false;uint8_t flags=b[p++],lo=b[p++],hi=b[p++];if(flags==255){if(lo||hi)return false;f.value=NAN;return true;}f.value=pack24(flags,lo,hi);uint16_t speed;return fan_state(f,flags,speed);}
 case StateEncoding::Lock:{uint8_t v=b[p++];if(v>7)return false;f.value=v?float(v):NAN;return true;}
 case StateEncoding::Valve:{if(b.size()-p<2)return false;uint8_t pos=b[p++],op=b[p++];if(pos==255&&op==0){f.value=NAN;return true;}f.value=pack24(pos,op,0);return valve_state(f.value,pos,op);}
 case StateEncoding::Boolean:{uint8_t v=b[p++];if(v>2)return false;f.value=v==2?NAN:float(v);return true;}
 case StateEncoding::Text:if(b[p]==255){++p;f.text.clear();f.text_valid=false;return true;}f.text_valid=true;return getstr(b,p,f.text,MAX_TEXT_BYTES)&&valid_text(f.text);
 default:return false;}
}
// Common descriptor engine delegates only the capability-specific payload.
inline bool put_entity_traits(Bytes &b,const Field &f,bool extended){
 const auto *schema=entity_schema(f.kind);if(!schema||(schema->extended_only&&!extended))return false;
 switch(schema->traits){
 case TraitEncoding::None:return true;
 case TraitEncoding::Fan:if(!fan_traits_valid(f))return false;b.insert(b.end(),{f.actuator_traits,uint8_t(f.fan_speed_count),uint8_t(f.fan_speed_count>>8)});return true;
 case TraitEncoding::Lock:case TraitEncoding::Valve:if(f.actuator_traits&~(schema->traits==TraitEncoding::Lock?3:7))return false;b.push_back(f.actuator_traits);return true;
 case TraitEncoding::Climate:{if(!valid_climate_traits(f))return false;b.insert(b.end(),{f.climate_modes,f.climate_flags,f.climate_unit});for(float v:{f.minimum,f.maximum,f.step,f.climate_current_step})put_float(b,v);return true;}
 case TraitEncoding::Cover:{if((f.cover_traits&~63))return false;b.push_back(f.cover_traits);return true;}
 case TraitEncoding::Light:{if(!valid_light_traits(f))return false;b.push_back(uint8_t(f.light_modes.size()));b.insert(b.end(),f.light_modes.begin(),f.light_modes.end());put_float(b,f.minimum);put_float(b,f.maximum);return true;}
 case TraitEncoding::Select:{if(!valid_options(f.options))return false;b.push_back(uint8_t(f.options.size()));for(const auto &o:f.options)if(!putstr(b,o,MAX_TEXT_BYTES))return false;return true;}
 case TraitEncoding::Number:{if(!valid_number_traits(f.minimum,f.maximum,f.step))return false;put_float(b,f.minimum);put_float(b,f.maximum);put_float(b,f.step);return true;}
 }return false;
}
inline bool get_entity_traits(const Bytes &b,size_t &p,Field &f,bool extended){
 const auto *schema=entity_schema(f.kind);if(!schema||(schema->extended_only&&!extended)||p>b.size())return false;
 switch(schema->traits){
 case TraitEncoding::None:return true;
 case TraitEncoding::Fan:if(b.size()-p<3)return false;f.actuator_traits=b[p++];f.fan_speed_count=uint16_t(b[p])|(uint16_t(b[p+1])<<8);p+=2;return fan_traits_valid(f);
 case TraitEncoding::Lock:case TraitEncoding::Valve:if(p>=b.size()||(b[p]&~(schema->traits==TraitEncoding::Lock?3:7)))return false;f.actuator_traits=b[p++];return true;
 case TraitEncoding::Climate:{if(b.size()-p<19)return false;f.climate_modes=b[p++];f.climate_flags=b[p++];f.climate_unit=b[p++];f.minimum=get_float(b.data()+p);f.maximum=get_float(b.data()+p+4);f.step=get_float(b.data()+p+8);f.climate_current_step=get_float(b.data()+p+12);p+=16;if(!valid_climate_traits(f))return false;return true;}
 case TraitEncoding::Cover:{if(p>=b.size()||(b[p]&~63))return false;f.cover_traits=b[p++];return true;}
 case TraitEncoding::Light:{if(p>=b.size())return false;auto count=b[p++];if(!count||count>9||b.size()-p<size_t(count)+8)return false;f.light_modes.assign(b.begin()+p,b.begin()+p+count);p+=count;f.minimum=get_float(b.data()+p);f.maximum=get_float(b.data()+p+4);p+=8;if(!valid_light_traits(f))return false;return true;}
 case TraitEncoding::Select:{if(p>=b.size())return false;auto count=b[p++];if(!count||count>MAX_SELECT_OPTIONS)return false;f.options.reserve(count);for(unsigned j=0;j<count;++j){std::string o;if(!getstr(b,p,o,MAX_TEXT_BYTES))return false;f.options.push_back(std::move(o));}if(!valid_options(f.options))return false;return true;}
 case TraitEncoding::Number:{if(b.size()-p<12)return false;f.minimum=get_float(b.data()+p);f.maximum=get_float(b.data()+p+4);f.step=get_float(b.data()+p+8);p+=12;if(!valid_number_traits(f.minimum,f.maximum,f.step))return false;return true;}
 }return false;
}
// Shared gateway-side validation; node adapters still validate live capabilities.
inline bool entity_command_allowed(const Field &f,Operation op,float value,const LightCommand &light,const ClimateCommand &climate){
 const auto *schema=entity_schema(f.kind);if(!schema||op==Operation::None||schema->command!=op)return false;
 switch(op){
 case Operation::SetSwitch:return value==0||value==1;
 case Operation::PressButton:return value==0;
 case Operation::SetNumber:return number_allowed(value,f.minimum,f.maximum,f.step);
 case Operation::SetSelect:return select_allowed(value,f.options.size());
 case Operation::SetLight:return light_allowed(f,light);
 case Operation::SetClimate:return climate_allowed(f,climate);
 case Operation::SetCover:return cover_allowed(f.cover_traits,value);
 case Operation::SetFan:return fan_allowed(f,value);
 case Operation::SetLock:return lock_allowed(f.actuator_traits,value);
 case Operation::SetValve:return valve_allowed(f.actuator_traits,value);
 default:return false;
 }
}
// Canonical state bytes match the former copy-and-zero fingerprint path.
inline bool put_neutral_value(Bytes &b,const Field &f){
 const auto *schema=entity_schema(f.kind);if(!schema)return false;
 switch(schema->state){
 case StateEncoding::Float:b.insert(b.end(),4,0);return true;
 case StateEncoding::Option:case StateEncoding::Boolean:case StateEncoding::Text:case StateEncoding::Lock:b.push_back(0);return true;
 case StateEncoding::Light:b.insert(b.end(),12,0);return true;
 case StateEncoding::Climate:b.push_back(255);b.insert(b.end(),13,0);return true;
 case StateEncoding::Cover:case StateEncoding::Fan:b.insert(b.end(),3,0);return true;
 case StateEncoding::Valve:b.insert(b.end(),2,0);return true;
 case StateEncoding::None:return true;
 }return false;
}
inline bool encode_typed(const Snapshot &s,Bytes &b,bool neutral=false){
 b={0,s.extended?EXTENDED_DESCRIPTOR:TYPED_DESCRIPTOR};if((!s.extended&&!typed(s))||!valid_id(s.name,true)||!putstr(b,s.name,31)||!putstr(b,s.friendly,63)||s.fields.empty()||s.fields.size()>(s.extended?MAX_ENTITIES:LEGACY_ENTITIES))return false;
 b.push_back(uint8_t(s.fields.size()));std::array<const std::string*,MAX_ENTITIES> ids{};size_t used=0;
 for(const auto &f:s.fields){if(!valid_id(f.id)||std::any_of(ids.begin(),ids.begin()+used,[&](auto id){return *id==f.id;})||f.decimals>7)return false;ids[used++]=&f.id;
  b.push_back(uint8_t(f.kind));if(!putstr(b,f.id,31)||!putstr(b,f.name,63)||!putstr(b,f.unit,16)||!putstr(b,f.cls,24))return false;
  b.push_back(f.decimals);if(!put_entity_traits(b,f,s.extended))return false;if(s.extended){if(f.category>2||(f.kind==EntityKind::Numeric&&f.state_class>4)||!valid_text(f.icon)||f.icon.size()>63||!putstr(b,f.icon,63))return false;b.push_back(f.category);b.push_back(f.kind==EntityKind::Numeric?f.state_class:0);}
  if(!(neutral?put_neutral_value(b,f):put_typed_value(b,f)))return false;
 }return b.size()<=(s.extended?MAX_DESCRIPTOR:LEGACY_DESCRIPTOR);
}
inline bool decode_typed(const Bytes &b,Snapshot &out){
 if(b.size()<3||b.size()>MAX_DESCRIPTOR||b[0]!=0||(b[1]!=TYPED_DESCRIPTOR&&b[1]!=EXTENDED_DESCRIPTOR))return false;
 Snapshot s;s.extended=b[1]==EXTENDED_DESCRIPTOR;if(!s.extended&&b.size()>LEGACY_DESCRIPTOR)return false;size_t p=2;if(!getstr(b,p,s.name,31)||!valid_id(s.name,true)||!getstr(b,p,s.friendly,63)||p>=b.size())return false;
 unsigned n=b[p++];if(!n||n>(s.extended?MAX_ENTITIES:LEGACY_ENTITIES))return false;s.fields.reserve(n);
 for(unsigned i=0;i<n;++i){if(p>=b.size())return false;Field f;f.kind=EntityKind(b[p++]);if(!getstr(b,p,f.id,31)||!valid_id(f.id)||std::any_of(s.fields.begin(),s.fields.end(),[&](const Field &old){return old.id==f.id;})||!getstr(b,p,f.name,63)||!getstr(b,p,f.unit,16)||!getstr(b,p,f.cls,24)||p>=b.size())return false;
 f.decimals=b[p++];if(!get_entity_traits(b,p,f,s.extended))return false;if(s.extended){if(!getstr(b,p,f.icon,63)||!valid_text(f.icon)||b.size()-p<2)return false;f.category=b[p++];f.state_class=b[p++];if(f.category>2||f.state_class>4||(f.kind!=EntityKind::Numeric&&f.state_class!=0))return false;}if(f.decimals>7||!get_typed_value(b,p,f))return false;s.fields.push_back(std::move(f));}
 if(p!=b.size()||(!s.extended&&!typed(s)))return false;
 out=std::move(s);return true;
}
inline bool encode_modern(const Snapshot &s,Bytes &b){if(s.extended||typed(s))return encode_typed(s,b);if(!encode(s,b)||b.size()>=LEGACY_DESCRIPTOR)return false;b.insert(b.begin(),MODERN_SNAPSHOT);return true;}
inline bool decode_snapshot(const Bytes &b,Snapshot &s,bool &modern){modern=!b.empty()&&b[0]==MODERN_SNAPSHOT;if(!modern)return decode(b,s);if(b.size()>=2&&(b[1]==TYPED_DESCRIPTOR||b[1]==EXTENDED_DESCRIPTOR))return decode_typed(b,s);return decode(Bytes(b.begin()+1,b.end()),s);}
// Numeric fingerprints and compact frames are byte-identical to alpha1.
inline uint32_t schema_fingerprint(const Snapshot &s){Bytes b;if(!((s.extended||typed(s))?encode_typed(s,b,true):encode(s,b,true)))return 0;uint32_t h=2166136261u;for(auto v:b){h^=v;h*=16777619u;}return h;}
inline bool is_compact(const Bytes &b){return b.size()>=2&&b[0]==0&&b[1]==0;}
inline bool encode_values(const Snapshot &s,Bytes &b){auto h=schema_fingerprint(s);if(!h)return false;b={0,0};put32(b,h);b.push_back(uint8_t(s.fields.size()));for(auto &f:s.fields)if(!put_typed_value(b,f))return false;return b.size()<=(s.extended?MAX_DESCRIPTOR:LEGACY_DESCRIPTOR);}
inline bool decode_values(const Bytes &b,const Snapshot &descriptor,Snapshot &out){if(!is_compact(b)||b.size()<7||b.size()>(descriptor.extended?MAX_DESCRIPTOR:LEGACY_DESCRIPTOR)||b[6]!=descriptor.fields.size()||get32(b.data()+2)!=schema_fingerprint(descriptor))return false;Snapshot s=descriptor;size_t p=7;for(auto &f:s.fields)if(!get_typed_value(b,p,f))return false;if(p!=b.size())return false;out=std::move(s);return true;}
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
