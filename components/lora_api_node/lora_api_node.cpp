#include "lora_api_node.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_mac.h>
#include <nvs.h>
namespace esphome::lora_api_node {
using namespace lora_api_wire;
static const char *const TAG="lora_api_node";
void LoraApiNode::setup(){
 if(!radio_||esp_read_mac(mac_.data(),ESP_MAC_WIFI_STA)!=ESP_OK){mark_failed();return;}
 // Reserve a new persistent boot epoch before sending any encrypted frame.
 nvs_handle_t handle; if(nvs_open("lora_api_node",NVS_READWRITE,&handle)!=ESP_OK){mark_failed();return;}
 uint32_t old=0;esp_err_t e=nvs_get_u32(handle,"epoch",&old);if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
 if(e==ESP_OK&&old!=UINT32_MAX){boot_=old+1;e=nvs_set_u32(handle,"epoch",boot_);if(e==ESP_OK)e=nvs_commit(handle);}else e=ESP_FAIL;
 nvs_close(handle);if(e!=ESP_OK){ESP_LOGE(TAG,"Cannot reserve nonce epoch");mark_failed();return;}
 next_snapshot_=millis()+15000;ESP_LOGI(TAG,"Radio node ready, epoch %u",unsigned(boot_));
}
void LoraApiNode::observe_nmea(const std::vector<uint8_t>& bytes){int fix=rmc_fix(bytes);if(fix<0)return;rmc_seen_=true;fix_valid_=fix==1;last_rmc_=millis();}
void LoraApiNode::loop(){
 if(is_failed())return;uint32_t now=millis();
 if(!sending_&&int32_t(now-next_snapshot_)>=0){
  next_snapshot_=now+180000; if(seq_==UINT32_MAX){mark_failed();return;}++seq_;
  for(size_t i=0;i<sources_.size();i++){
   auto &f=snapshot_.fields[i];f.value=sources_[i]->has_state()?sources_[i]->state:NAN;
   bool position=f.id=="latitude"||f.id=="longitude"||f.id=="altitude"||f.id=="speed"||f.id=="course";
   bool gps_live=rmc_seen_&&uint32_t(now-last_rmc_)<5000;
   if((position&&(!gps_live||!fix_valid_))||((f.id=="satellites"||f.id=="hdop")&&!gps_live))f.value=NAN;
  }
  if(!encode(snapshot_,payload_)){ESP_LOGE(TAG,"Snapshot too large or invalid");return;}
  part_=0;count_=(payload_.size()+CHUNK-1)/CHUNK;sending_=true;next_part_=now;
 }
 if(!sending_||int32_t(now-next_part_)<0)return;
 size_t off=part_*CHUNK,len=std::min(CHUNK,payload_.size()-off);Header h{mac_,boot_,seq_,uint8_t(part_),uint8_t(count_)};Bytes packet;
 if(seal(key_,h,payload_.data()+off,len,packet)){
  auto result=radio_->transmit_packet(packet.data(),packet.size());ESP_LOGD(TAG,"Snapshot %u part %u/%u radio result %d",unsigned(seq_),unsigned(part_+1),unsigned(count_),int(result));
 }else ESP_LOGE(TAG,"Encryption failed");
 ++part_;if(part_>=count_)sending_=false;else next_part_=millis()+2000;
}
void LoraApiNode::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Node: %s (%u numeric sensors), snapshot every 180s",snapshot_.name.c_str(),unsigned(sources_.size()));}
}
