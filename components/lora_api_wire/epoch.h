#pragma once
#include <nvs.h>
#include <cstdint>
namespace esphome::lora_api_wire {
// Commit the next epoch before transmitting anything. A failed commit or exhausted counter
// must stop transmission; resetting NVS requires a new key to preserve nonce uniqueness.
inline bool reserve_epoch(const char *ns,uint32_t &epoch){nvs_handle_t h;if(nvs_open(ns,NVS_READWRITE,&h)!=ESP_OK)return false;uint32_t old=0;auto e=nvs_get_u32(h,"epoch",&old);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;if(e==ESP_OK&&old!=UINT32_MAX){epoch=old+1;e=nvs_set_u32(h,"epoch",epoch);if(e==ESP_OK)e=nvs_commit(h);}else e=ESP_FAIL;nvs_close(h);return e==ESP_OK;}
}
