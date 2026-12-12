#pragma once
#include <cstdint>
#include <array>
#include <cmath>
namespace esphome::lora_radio_ctrl {
// Fixed EU868 qualification subset, not a general regulatory authorization.
// Requested profile is distinct from active PHY. Same-link comparison deliberately ignores power.
struct Profile {
  uint32_t frequency_khz=868300;
  uint16_t bandwidth_khz=125;
  uint8_t sf=7, cr=5, preamble=8;
  int8_t power=10;
  bool valid(int max_power) const {
    return (frequency_khz==868100 || frequency_khz==868300 || frequency_khz==868500) &&
      (bandwidth_khz==125 || bandwidth_khz==250) &&
      frequency_khz>=868000u+bandwidth_khz/2u+1u && frequency_khz<=868600u-bandwidth_khz/2u-1u &&
      sf>=7 && sf<=12 && cr>=5 && cr<=8 && preamble>=8 && preamble<=32 &&
      power>=-3 && power<=max_power && max_power<=22;
  }
  bool same_link(const Profile &o) const {
    return frequency_khz==o.frequency_khz && bandwidth_khz==o.bandwidth_khz && sf==o.sf && cr==o.cr && preamble==o.preamble;
  }
};
// Versioned, padding-independent storage. Corruption/unknown versions rejected.
using StoredProfile=std::array<uint8_t,10>;
inline StoredProfile encode(const Profile &p) {
  return {1,uint8_t(p.frequency_khz>>16),uint8_t(p.frequency_khz>>8),uint8_t(p.frequency_khz),
    uint8_t(p.bandwidth_khz),p.sf,p.cr,p.preamble,uint8_t(p.power+3),0};
}
inline bool decode(const StoredProfile &b,int cap,Profile &out) {
  if(b[0]!=1 || b[9]!=0 || b[8]>25) return false;
  Profile p; p.frequency_khz=(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3];
  p.bandwidth_khz=b[4];p.sf=b[5];p.cr=b[6];p.preamble=b[7];p.power=int8_t(int(b[8])-3);
  if(!p.valid(cap)) return false;
  out=p;return true;
}
class RadioBackend {
 public:
  virtual bool configure_power(int8_t power)=0;
  virtual ~RadioBackend()=default;
};
// Only local TX power can change until the migration protocol exists.
inline bool apply_local(RadioBackend &backend, const Profile &requested, Profile &active, int cap) {
  if(!requested.valid(cap)) return false;
  if(requested.power==active.power) return true;
  if(!backend.configure_power(requested.power)) return false;
  active.power=requested.power; return true;
}
}
