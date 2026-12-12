#pragma once
#include <cstddef>
namespace esphome::select {class Select {public:void publish_state(size_t){} protected:virtual void control(size_t)=0;};}
