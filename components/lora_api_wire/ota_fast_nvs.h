#pragma once
#include "ota_fast_migration.h"
#include "nvs.h"
namespace esphome::lora_api_wire::ota {
class NvsFastStore {
 public:
 JobLoad load(FastRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_fast",NVS_READWRITE,&h)!=ESP_OK)return JobLoad::Error;size_t n=r.size();auto e=nvs_get_blob(h,"intent",r.data(),&n);nvs_close(h);return e==ESP_ERR_NVS_NOT_FOUND?JobLoad::Missing:e==ESP_OK&&n==r.size()?JobLoad::Present:JobLoad::Error;}
 bool save(const FastRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_fast",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_blob(h,"intent",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
};
}
