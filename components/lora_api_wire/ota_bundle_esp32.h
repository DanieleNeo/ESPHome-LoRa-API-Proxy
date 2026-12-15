#pragma once
#include "ota_bundle_banks.h"
#include <esp_partition.h>
#include <nvs.h>
namespace esphome::lora_api_wire::ota {
// Fixed, dedicated custom data subtype. Never use app/NVS/filesystem slots.
class Esp32BundleBanks {
 public:
 static constexpr auto SUBTYPE=static_cast<esp_partition_subtype_t>(0x40);
 bool locate(){p_[0]=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,SUBTYPE,"lap_bundle_a");p_[1]=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,SUBTYPE,"lap_bundle_b");
  if(!p_[0]||!p_[1]||p_[0]->address%4096||p_[1]->address%4096||p_[0]->size%4096||p_[1]->size%4096||!p_[0]->size||!p_[1]->size||!(uint64_t(p_[0]->address)+p_[0]->size<=p_[1]->address||uint64_t(p_[1]->address)+p_[1]->size<=p_[0]->address)){p_={};return false;}return true;}
 size_t capacity(unsigned b)const{return b<2&&p_[b]?p_[b]->size:0;}
 bool erase(unsigned b,size_t o,size_t n){return bounds(b,o,n)&&o%4096==0&&n%4096==0&&esp_partition_erase_range(p_[b],o,n)==ESP_OK;}
 bool write(unsigned b,size_t o,const uint8_t *p,size_t n){return p&&bounds(b,o,n)&&o%16==0&&n%16==0&&esp_partition_write(p_[b],o,p,n)==ESP_OK;}
 bool read(unsigned b,size_t o,uint8_t *p,size_t n)const{return p&&bounds(b,o,n)&&esp_partition_read(p_[b],o,p,n)==ESP_OK;}
 private:bool bounds(unsigned b,size_t o,size_t n)const{auto cap=capacity(b);return cap&&o<=cap&&n<=cap-o;}
 std::array<const esp_partition_t*,2> p_{};
};
class NvsBundleSelector {
 public:JobLoad load(BundleSelector &r){nvs_handle_t h;if(nvs_open("lap_ota_bundle",NVS_READWRITE,&h)!=ESP_OK)return JobLoad::Error;size_t n=r.size();auto e=nvs_get_blob(h,"selected",r.data(),&n);nvs_close(h);return e==ESP_ERR_NVS_NOT_FOUND?JobLoad::Missing:e==ESP_OK&&n==r.size()?JobLoad::Present:JobLoad::Error;}
 bool save(const BundleSelector &r){nvs_handle_t h;if(nvs_open("lap_ota_bundle",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_blob(h,"selected",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
};
}
