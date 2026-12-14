#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::cover {
struct CoverTraits {bool pos=true,tilt=true,stop=true,toggle=true,stop_tilt=true,assumed=false;bool get_is_assumed_state()const{return assumed;}bool get_supports_position()const{return pos;}bool get_supports_tilt()const{return tilt;}bool get_supports_stop()const{return stop;}bool get_supports_toggle()const{return toggle;}bool get_supports_stop_tilt()const{return stop_tilt;}};
enum CoverOperation:uint8_t{COVER_OPERATION_IDLE=0,COVER_OPERATION_OPENING=1,COVER_OPERATION_CLOSING=2};
struct Cover:sensor::Sensor{CoverTraits traits;float position=0,tilt=1;CoverOperation current_operation=COVER_OPERATION_IDLE;unsigned calls=0,stops=0;CoverTraits get_traits()const{return traits;}struct Call{Cover*s;float p=NAN,t=NAN;bool stop=false,stop_tilt=false,toggle=false;void set_command_stop(){stop=true;}void set_command_stop_tilt(){stop_tilt=true;}void set_command_toggle(){toggle=true;}void set_position(float x){p=x;}void set_tilt(float x){t=x;}void perform(){++s->calls;if(stop||stop_tilt){++s->stops;s->current_operation=COVER_OPERATION_IDLE;return;}if(toggle)p=s->position==0?1:0;if(std::isfinite(p)){s->current_operation=p>s->position?COVER_OPERATION_OPENING:COVER_OPERATION_CLOSING;s->position=p;}if(std::isfinite(t))s->tilt=t;}};Call make_call(){return {this};}};
}
