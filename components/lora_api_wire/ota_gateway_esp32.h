#pragma once
#include "ota_gateway_owner.h"
#include "ota_supervisor_nvs.h"
#include "ota_fast_nvs.h"
#include "ota_manifest_mbedtls.h"
namespace esphome::lora_api_wire::ota {
// ESP32 composition point. Caller supplies a *qualified* durable VFS upload
// adapter and opener, plus an authenticated transport endpoint. No implicit filesystem
// formatting, no automatic network listener, no automatic job permission.
template<class Gateway,class Upload,class Open> class Esp32GatewayOtaOwner {
 public:
 Esp32GatewayOtaOwner(Gateway &gateway,Upload &upload,Open open):gateway_(gateway),owner(gateway,jobs_,fast_,upload,std::move(open),crypto_){}
 Esp32GatewayOtaOwner(const Esp32GatewayOtaOwner&)=delete;Esp32GatewayOtaOwner& operator=(const Esp32GatewayOtaOwner&)=delete;
 // Trusted local setup after radio/NVS initialization. This registers only
 // the supervisor tick, not an actual network listener or filesystem mount.
 // Owner must live for the complete gateway lifetime.
 bool attach(){if(attached_||!owner.recover())return false;attached_=gateway_.set_local_ota_tick([this](uint32_t t){owner.tick(t);});return attached_;}
 private:
 Gateway &gateway_;bool attached_=false;
 NvsJobStore jobs_;NvsFastStore fast_;MbedTlsCrypto crypto_;
 public:
 GatewayOtaOwner<Gateway,NvsJobStore,NvsFastStore,Upload,Open,MbedTlsCrypto> owner;
};
}
