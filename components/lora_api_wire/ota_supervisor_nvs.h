#pragma once
#include "ota_supervisor.h"
#include "nvs.h"
namespace esphome::lora_api_wire::ota {
// Single atomic job record. On ambiguous commits the supervisor blocks until
// this record is reread. No runtime RF nonce or unverified progress persisted.
class NvsJobStore {
 public:
 JobLoad load(JobRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_job",NVS_READONLY,&h)!=ESP_OK&&nvs_open("lap_ota_job",NVS_READWRITE,&h)!=ESP_OK)return JobLoad::Error;
  size_t len=r.size();auto e=nvs_get_blob(h,"journal",r.data(),&len);nvs_close(h);return e==ESP_ERR_NVS_NOT_FOUND?JobLoad::Missing:e==ESP_OK&&len==r.size()?JobLoad::Present:JobLoad::Error;}
 bool save(const JobRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_job",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_blob(h,"journal",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
};
}
