#pragma once
#include <cstddef>
#include <string>
namespace esphome::select {
class Select {
 public:
  size_t published=static_cast<size_t>(-1);
  // Match the native ESPHome 2026.11.3 overload set. A literal 0 must
  // not silently compile as an index when the pointer overload is present.
  void publish_state(const std::string &state) { publish_state(state.c_str()); }
  void publish_state(const char *state);  // String publication is not simulated.
  void publish_state(size_t index) { published=index; }
 protected:
  virtual void control(size_t)=0;
};
}
