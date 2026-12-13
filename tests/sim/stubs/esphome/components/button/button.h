#pragma once
#include "esphome/components/sensor/sensor.h"
namespace esphome::button {class Button:public sensor::Sensor {public:virtual ~Button()=default;void press(){press_action();} protected:virtual void press_action()=0;};}
