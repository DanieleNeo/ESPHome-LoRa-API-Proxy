#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::fan {
enum class FanDirection { FORWARD=0,REVERSE=1 };
struct FanTraits {bool osc=true,spd=true,dir=true;int count=100;bool supports_oscillation()const{return osc;}bool supports_speed()const{return spd;}bool supports_direction()const{return dir;}int supported_speed_count()const{return count;}};
struct Fan:sensor::Sensor{bool state=false,oscillating=false;int speed=0;FanDirection direction=FanDirection::FORWARD;FanTraits traits;unsigned calls=0;FanTraits get_traits()const{return traits;}struct Call{Fan*s;int on=-1,osc=-1,dir=-1,speed=-1;void set_state(bool x){on=x;}void set_oscillating(bool x){osc=x;}void set_direction(FanDirection x){dir=int(x);}void set_speed(int x){speed=x;}void perform(){++s->calls;if(on>=0)s->state=on;if(osc>=0)s->oscillating=osc;if(dir>=0)s->direction=FanDirection(dir);if(speed>=0)s->speed=speed;}};Call make_call(){return {this};}};
}
