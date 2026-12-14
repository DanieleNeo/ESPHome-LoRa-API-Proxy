#pragma once
#include "esphome/components/sensor/sensor.h"
#include <vector>
#include <algorithm>
namespace esphome::light {
enum class ColorMode:uint8_t {UNKNOWN=0,ON_OFF=1,BRIGHTNESS=3,RGB=35,RGB_COLOR_TEMPERATURE=47};
struct Traits{std::vector<uint8_t> modes{35};float lo=0,hi=0;bool supports_color_mode(ColorMode m)const{return std::find(modes.begin(),modes.end(),uint8_t(m))!=modes.end();}float get_min_mireds()const{return lo;}float get_max_mireds()const{return hi;}};
struct Values{ColorMode mode=ColorMode::RGB;bool on=false;float brightness=1,cb=1,r=1,g=1,b=1,w=1,cw=1,ww=1,ct=250;ColorMode get_color_mode()const{return mode;}bool is_on()const{return on;}float get_brightness()const{return brightness;}float get_color_brightness()const{return cb;}float get_red()const{return r;}float get_green()const{return g;}float get_blue()const{return b;}float get_white()const{return w;}float get_cold_white()const{return cw;}float get_warm_white()const{return ww;}float get_color_temperature()const{return ct;}};
struct LightState: sensor::Sensor{Traits traits;Values remote_values;unsigned calls=0;uint32_t transition=0;Traits get_traits()const{return traits;}struct Call{LightState *s;Values v;uint32_t t=0;void set_color_mode(ColorMode m){v.mode=m;}void set_state(bool x){v.on=x;}void set_brightness(float x){v.brightness=x;}void set_red(float x){v.r=x;}void set_green(float x){v.g=x;}void set_blue(float x){v.b=x;}void set_white(float x){v.w=x;}void set_color_temperature(float x){v.ct=x;}void set_transition_length(uint32_t x){t=x;}void set_color_brightness(float x){v.cb=x;}void set_cold_white(float x){v.cw=x;}void set_warm_white(float x){v.ww=x;}void perform(){s->remote_values=v;s->transition=t;++s->calls;}};Call make_call(){return {this,remote_values};}};
}
