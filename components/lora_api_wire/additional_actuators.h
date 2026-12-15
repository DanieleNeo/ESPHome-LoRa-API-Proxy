#pragma once
// Included after the common pack24 helpers by control.h.
constexpr uint8_t FAN_OSC=1,FAN_SPEED=2,FAN_DIR=4;
constexpr uint8_t FN_ON=1,FN_OSC=2,FN_DIR=4,FN_SPEED=8;
constexpr uint8_t LOCK_ASSUMED=1,LOCK_OPEN=2;
constexpr uint8_t VALVE_ASSUMED=1,VALVE_POSITION=2,VALVE_STOP=4;
inline bool fan_traits_valid(const Field &f){return !(f.actuator_traits&~7)&&bool(f.actuator_traits&FAN_SPEED)==bool(f.fan_speed_count);}
inline bool fan_state(const Field &f,uint8_t &flags,uint16_t &speed){
 if(std::isnan(f.value)){flags=255;speed=0;return true;}
 uint8_t lo,hi;if(!unpack24(f.value,flags,lo,hi)||flags>7)return false;
 speed=uint16_t(lo)|(uint16_t(hi)<<8);
 return (!(flags&2)||(f.actuator_traits&FAN_OSC))&&(!(flags&4)||(f.actuator_traits&FAN_DIR))&&speed<=f.fan_speed_count;
}
inline bool fan_command(float value,uint8_t &mask,uint8_t &flags,uint16_t &speed){
 uint8_t a,b,c;if(!unpack24(value,a,b,c))return false;
 mask=a&15;flags=a>>4;speed=uint16_t(b)|(uint16_t(c)<<8);
 return mask&&!(flags&~7)&&!(flags&~mask)&&((mask&FN_SPEED)?speed>0:speed==0);
}
inline float fan_pack_command(uint8_t mask,uint8_t flags,uint16_t speed){return pack24(mask|(flags<<4),uint8_t(speed),uint8_t(speed>>8));}
inline bool fan_allowed(const Field &f,float value){uint8_t mask,flags;uint16_t speed;return fan_traits_valid(f)&&fan_command(value,mask,flags,speed)&&(!(mask&FN_OSC)||(f.actuator_traits&FAN_OSC))&&(!(mask&FN_DIR)||(f.actuator_traits&FAN_DIR))&&(!(mask&FN_SPEED)||((f.actuator_traits&FAN_SPEED)&&speed<=f.fan_speed_count));}
inline bool lock_state_valid(float v){return std::isfinite(v)&&v>=0&&v<=7&&std::floor(v)==v;}
inline bool lock_allowed(uint8_t traits,float v){return !(traits&~3)&&(v==0||v==1||(v==2&&(traits&LOCK_OPEN)));}
inline bool valve_state(float v,uint8_t &pos,uint8_t &op){if(std::isnan(v)){pos=255;op=0;return true;}uint8_t z;return unpack24(v,pos,op,z)&&!z&&(pos<=100||pos==255)&&op<=2;}
inline bool valve_allowed(uint8_t traits,float v){uint8_t f,p,t;return !(traits&~7)&&cover_command(v,f,p,t)&&((f==CV_STOP&&(traits&VALVE_STOP))||(f==CV_POSITION&&((traits&VALVE_POSITION)||p==0||p==100)));}
inline bool motion_stop(Operation op,float v){return (op==Operation::SetCover||op==Operation::SetValve)&&cover_stop(v);}
