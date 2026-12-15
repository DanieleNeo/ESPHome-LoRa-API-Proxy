#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::valve {
enum ValveOperation:uint8_t{VALVE_OPERATION_IDLE=0,VALVE_OPERATION_OPENING=1,VALVE_OPERATION_CLOSING=2};
struct ValveTraits{bool assumed=false,pos=true,stop=true;bool get_is_assumed_state()const{return assumed;}bool get_supports_position()const{return pos;}bool get_supports_stop()const{return stop;}};
struct Valve:sensor::Sensor{ValveTraits traits;float position=0;ValveOperation current_operation=VALVE_OPERATION_IDLE;unsigned calls=0,stops=0;ValveTraits get_traits()const{return traits;}struct Call{Valve*s;float p=NAN;bool stop=false;void set_command_stop(){stop=true;}void set_position(float x){p=x;}void perform(){++s->calls;if(stop){++s->stops;s->current_operation=VALVE_OPERATION_IDLE;return;}if(std::isfinite(p)){s->current_operation=p>s->position?VALVE_OPERATION_OPENING:VALVE_OPERATION_CLOSING;s->position=p;}}};Call make_call(){return {this};}};
}
