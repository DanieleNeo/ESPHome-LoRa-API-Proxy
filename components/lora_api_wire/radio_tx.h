#pragma once
#include "esphome/components/sx126x/sx126x.h"
#include "wire.h"
// The native driver gained asynchronous TX in the 2026.12 development cycle.
// Detect the actual header rather than forcing a new ESPHome version on deployments.
#if __has_include("esphome/components/sx126x/sx126x_radio.h")
#define LAP_NATIVE_ASYNC 1
#else
#define LAP_NATIVE_ASYNC 0
#endif
namespace esphome::lora_api_wire {
inline bool radio_idle(sx126x::SX126x *radio) {
  if (!radio || !radio->is_ready()) return false;
#if LAP_NATIVE_ASYNC
  return !radio->is_transmitting() && !radio->is_receiving();
#else
  return true;
#endif
}
// One in-flight frame per endpoint. Completion is consumed by the protocol state
// machine, never by a new TX from within the radio callback. The legacy backend
// synthesizes completion after its blocking driver call returns.
class RadioTx
#if LAP_NATIVE_ASYNC
    : public sx126x::SX126xTransmitListener
#endif
{
 public:
  static constexpr const char *mode() { return LAP_NATIVE_ASYNC ? "native async" : "legacy synchronous"; }
  bool busy() const { return pending_ || completed_; }
  bool ready(sx126x::SX126x *radio) const { return !busy() && radio_idle(radio); }
  bool start(sx126x::SX126x *radio, const Bytes &packet) {
    if (!ready(radio)) return false;
#if LAP_NATIVE_ASYNC
    pending_=true;
    auto result=radio->start_transmit_async(this,packet.data(),packet.size());
    if (result==sx126x::SX126xError::SX126X_ERROR_BUSY) { pending_=false; return false; }
    if (result!=sx126x::SX126xError::SX126X_ERROR_NONE) on_transmit_complete(result);
#else
    auto result=radio->transmit_packet(packet.data(),packet.size());
    result_=int(result);completed_=true;
#endif
    return true;
  }
  bool take(int &result) {
    if (!completed_) return false;
    result=result_;completed_=false;return true;
  }
#if LAP_NATIVE_ASYNC
  void on_transmit_complete(sx126x::SX126xError result) override {
    result_=int(result);pending_=false;completed_=true;
  }
#endif
 private:
  bool pending_=false,completed_=false;
  int result_=0;
};
}
