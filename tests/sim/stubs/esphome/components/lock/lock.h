#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::lock {
enum LockState:uint8_t{LOCK_STATE_NONE=0,LOCK_STATE_LOCKED=1,LOCK_STATE_UNLOCKED=2,LOCK_STATE_JAMMED=3,LOCK_STATE_LOCKING=4,LOCK_STATE_UNLOCKING=5};
struct LockTraits{bool assumed=false,open=true,code=false;bool get_assumed_state()const{return assumed;}bool get_supports_open()const{return open;}bool get_requires_code()const{return code;}};
struct Lock:sensor::Sensor{LockTraits traits;LockState state=LOCK_STATE_LOCKED;unsigned calls=0,opens=0;void lock(){++calls;state=LOCK_STATE_LOCKED;}void unlock(){++calls;state=LOCK_STATE_UNLOCKED;}void open(){++calls;++opens;state=LOCK_STATE_UNLOCKED;}};
}
