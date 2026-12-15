#pragma once
// Optional ESP32 decoder adapter. Supply unmodified LZMA SDK C sources and
// define LAP_OTA_USE_LZMA_SDK in the dedicated integration build. This adapter
// has NOT been built against the real SDK/ESP32 in alpha6.
#if defined(LAP_OTA_USE_LZMA_SDK)
#include <array>
#include <cstddef>
#include <cstdint>
#include "LzmaDec.h"
namespace esphome::lora_api_wire::ota {
// Single-call LzmaDecode uses the caller output as dictionary. One bounded
// probability allocation, no general heap. Allocate this only while OTA armed.
class SdkLzma {
 public:
  static constexpr size_t WORKSPACE=20*1024;
  SdkLzma()=default;
  SdkLzma(const SdkLzma&)=delete;
  SdkLzma& operator=(const SdkLzma&)=delete;
  bool decode(const uint8_t *p,size_t n,uint8_t *out,size_t expected){
    if(!p||!out||!n||n>4096||!expected||expected>4096||arena_.used)return false;
    // Fixed LZMA1 lc=3, lp=0, pb=2, 4 KiB dictionary. EOS required.
    const Byte props[5]={0x5d,0x00,0x10,0x00,0x00};
    SizeT src=n,dst=expected;ELzmaStatus status=LZMA_STATUS_NOT_SPECIFIED;
    const auto rc=LzmaDecode(out,&dst,p,&src,props,5,LZMA_FINISH_END,&status,&arena_.api);
    return rc==SZ_OK&&src==n&&dst==expected&&status==LZMA_STATUS_FINISHED_WITH_MARK&&!arena_.used;
  }
 private:
  struct Arena {
    ISzAlloc api{alloc,release}; // first member; callback recovers owning arena
    alignas(std::max_align_t) std::array<uint8_t,WORKSPACE> bytes{};
    mutable bool used=false;
    static void *alloc(ISzAllocPtr ptr,size_t n){auto &a=*reinterpret_cast<const Arena*>(ptr);if(!n||n>WORKSPACE||a.used)return nullptr;a.used=true;return const_cast<uint8_t*>(a.bytes.data());}
    static void release(ISzAllocPtr ptr,void *p){auto &a=*reinterpret_cast<const Arena*>(ptr);if(p==a.bytes.data())a.used=false;}
  } arena_{};
};
}
#endif
