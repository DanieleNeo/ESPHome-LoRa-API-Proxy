#pragma once
#include "ota_stage_receipt.h"
#include "nvs.h"
namespace esphome::lora_api_wire::ota {
class NvsStageReceiptStore {
 public:
 LoadCheckpoint load(StageReceipt &r){nvs_handle_t h;if(nvs_open("lap_ota_stage",NVS_READONLY,&h)!=ESP_OK&&nvs_open("lap_ota_stage",NVS_READWRITE,&h)!=ESP_OK)return LoadCheckpoint::Error;
  size_t len=r.size();auto e=nvs_get_blob(h,"verified",r.data(),&len);nvs_close(h);return e==ESP_ERR_NVS_NOT_FOUND?LoadCheckpoint::Missing:e==ESP_OK&&len==r.size()?LoadCheckpoint::Present:LoadCheckpoint::Error;}
 bool save(const StageReceipt &r){nvs_handle_t h;if(nvs_open("lap_ota_stage",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_blob(h,"verified",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
};
}
