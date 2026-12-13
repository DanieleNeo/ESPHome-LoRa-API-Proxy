#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::number {
struct Traits {float lo=0,hi=100,step=1;float get_min_value()const{return lo;}float get_max_value()const{return hi;}float get_step()const{return step;}};
class Number:public sensor::Sensor {public:virtual ~Number()=default;Traits traits;void publish_state(float v){state=v;valid=true;}struct Call{Number *n;float v;Call &set_value(float value){v=value;return *this;}void perform(){n->control(v);}};Call make_call(){return {this,0};} protected:virtual void control(float)=0;};}
