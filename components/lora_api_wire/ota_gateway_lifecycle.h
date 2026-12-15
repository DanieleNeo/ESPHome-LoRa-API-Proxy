#pragma once
#include <atomic>
#include <cstdint>
namespace esphome::lora_api_wire::ota {
// Single main-thread grant/refresh/revoke. Worker only reads permit().
// No lease survives reset or a failed health check. Millis rollover safe.
class UploadLease {
 public:
 static constexpr uint32_t MAX_MS=600000, HEARTBEAT_MS=5000;
 bool grant(uint32_t now,uint32_t duration,bool healthy){
  if(active_.load()||!healthy||!duration||duration>MAX_MS)return false;
  start_.store(now);duration_.store(duration);heartbeat_.store(now);active_.store(true);return true;
 }
 bool permit(uint32_t now)const{
  if(!active_.load())return false;
  // The worker can sample its clock just before the main thread publishes
  // a slightly newer heartbeat. Treat that future sample as fresh, not as
  // a huge unsigned elapsed interval. Absolute lease bounds still apply.
  const uint32_t age=now-heartbeat_.load();
  return uint32_t(now-start_.load())<duration_.load()&&(age<HEARTBEAT_MS||age>=0x80000000u);
 }
 bool refresh(uint32_t now,bool healthy){if(!healthy||!permit(now)){revoke();return false;}heartbeat_.store(now);return true;}
 void revoke(){active_.store(false);}
 private:std::atomic<bool> active_{false};std::atomic<uint32_t> start_{0},duration_{0},heartbeat_{0};
};
// Main-thread latency tripwire. Measures entire owner poll, not just flash.
// A trip cannot undo an operation already dispatched; it blocks later ingress.
class UploadLatencyGuard {
 public:
 bool configure(uint32_t limit_us){if(!limit_us)return false;limit_=limit_us;return true;}
 bool observe(uint64_t elapsed_us){if(elapsed_us>peak_)peak_=elapsed_us;if(elapsed_us>limit_)tripped_=true;return !tripped_;}
 bool tripped()const{return tripped_;}uint64_t peak_us()const{return peak_;}
 void reset(){tripped_=false;peak_=0;}
 private:uint32_t limit_=20000;uint64_t peak_=0;bool tripped_=false;
};
}
