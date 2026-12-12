#pragma once
#include <cstddef>
namespace esphome::select {class Select {public:size_t published=static_cast<size_t>(-1);void publish_state(size_t index){published=index;} protected:virtual void control(size_t)=0;};}
