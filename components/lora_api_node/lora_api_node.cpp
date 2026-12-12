#include "lora_api_node.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/lora_api_wire/epoch.h"
#include <esp_mac.h>
#include <nvs.h>
namespace esphome::lora_api_node {
using namespace lora_api_wire;
static const char *const TAG="lora_api_node";
// Reserve an epoch before any encryption, then restore only settings allowed by local policy.
void LoraApiNode::setup(){
 if(!radio_||!radio_->is_ready()||esp_read_mac(mac_.data(),ESP_MAC_WIFI_STA)!=ESP_OK||!reserve_epoch("lora_api_node",boot_)||!control_key(key_,mac_,false,up_key_)){ESP_LOGE(TAG,"Cannot initialize radio identity/epoch/key");mark_failed();return;}
 if(!budget_.restore("lap_node_air",millis())){ESP_LOGE(TAG,"Cannot restore durable airtime budget");mark_failed();return;}
 ESP_LOGI(TAG,"Restored airtime debt: %u ms",unsigned(budget_.used));
 nvs_handle_t h;if(nvs_open("lap_node_cfg",NVS_READONLY,&h)==ESP_OK){uint32_t val=0;if(nvs_get_u32(h,"settings",&val)==ESP_OK){int32_t p=int32_t(val&255)-3;uint32_t t=val>>8;if(valid_operation(Operation::Power,p)&&p<=max_power_&&t>=MIN_INTERVAL&&t<=MAX_INTERVAL){power_=int8_t(p);interval_=t;}}nvs_close(h);}
 radio_->set_rx_start(true);radio_->set_pa_power(power_);radio_->configure();
 if(radio_->is_failed()){mark_failed();return;}
 next_snapshot_=millis()+15000;ESP_LOGI(TAG,"Radio node 0.4.2 ready, epoch %u, TX %d dBm, interval %u s",unsigned(boot_),int(power_),unsigned(interval_));
}
// Store interval and power together in one committed NVS value to avoid partially saved settings.
bool LoraApiNode::save_settings(int8_t power,uint32_t interval){nvs_handle_t h;if(nvs_open("lap_node_cfg",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_u32(h,"settings",(interval<<8)|uint32_t(int(power)+3));if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
void LoraApiNode::observe_nmea(const std::vector<uint8_t>& bytes){int fix=rmc_fix(bytes);if(fix<0)return;rmc_seen_=true;fix_valid_=fix==1;last_rmc_=millis();}
void LoraApiNode::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
 finish_tx();
 if(is_failed()||sending_||tx_.busy())return;
 Header h;Key k;Bytes b;Control c;
 if(!parse_header(packet,h)||h.version!=CONTROL_VERSION||h.count!=1||!control_key(key_,h.mac,true,k)||!unseal(k,packet,h,b)||!decode_control(b,c))return;
 // Commands do not acknowledge telemetry. Keep their response cache separate.
 const bool immediate=c.sequence==0;
 auto &cached=immediate?command_receipt_:receipt_packet_;
 auto &pending=immediate?command_receipt_pending_:receipt_pending_;
 auto &due=immediate?command_receipt_due_:receipt_due_;
 auto decision=response_guard_.check(h,c,mac_,boot_,seq_);
 if(decision==SessionGuard::Decision::Reject)return;
 if(decision==SessionGuard::Decision::Duplicate){if(!cached.empty()){pending=true;due=millis()+250;}return;}
 if(!immediate){waiting_=false;force_full_=false;}uint8_t status=0;uint32_t now=millis();
 // Enforce local policy even if a trusted gateway requests more power than allowed.
 if(c.op==Operation::Power){int8_t p=int8_t(c.value);if(p>max_power_||(p!=power_&&!radio_idle(radio_)))status=1;else if(p!=power_&&!save_settings(p,interval_))status=1;else if(p!=power_){radio_->set_pa_power(p);radio_->configure();if(radio_->is_failed()){status=1;save_settings(power_,interval_);}else power_=p;}}
 else if(c.op==Operation::Interval){uint32_t t=uint32_t(c.value);if(t!=interval_&&!save_settings(power_,t))status=1;else{interval_=t;next_snapshot_=now+interval_*1000u;}}
 else if(c.op==Operation::Snapshot){next_snapshot_=now+(immediate?1000u:10000u);}
 // Ping deliberately performs no mutation: its authenticated receipt is the response.
 if(control_seq_==UINT32_MAX){mark_failed();return;}
 Receipt r;r.target=h.mac;r.epoch=h.boot;r.sequence=h.seq;r.status=status;r.power=power_;r.interval=interval_;r.rssi=rssi;r.snr=snr;r.immediate=true;r.max_power=int8_t(max_power_);r.hardware_max=hardware_max_;r.profile=profile_;
 Header reply{mac_,boot_,++control_seq_,0,1,CONTROL_VERSION};auto raw=encode_receipt(r);cached.clear();
 if(seal(up_key_,reply,raw.data(),raw.size(),cached)){due=millis()+250;pending=true;}
 ESP_LOGD(TAG,"%s %u command %u result %u, TX %d dBm",immediate?"Immediate":"Snapshot ACK",unsigned(h.seq),unsigned(c.op),unsigned(status),int(power_));
}
// Start ACK timing only after the actual end of the last fragment, not after TX admission.
void LoraApiNode::finish_tx(){
 int result;if(!tx_.take(result))return;
 const auto kind=tx_kind_;tx_kind_=TxKind::None;
 if(kind==TxKind::Snapshot){
  ESP_LOGD(TAG,"Snapshot %u part %u/%u radio result %d",unsigned(seq_),unsigned(part_+1),unsigned(count_),result);
  ++part_;if(part_>=count_){sending_=false;waiting_=true;ack_deadline_=millis()+8500;}else next_part_=millis()+2000;
 }else if(kind==TxKind::CommandReceipt){ESP_LOGD(TAG,"Command receipt radio result %d",result);}
 else if(kind==TxKind::Receipt){ESP_LOGD(TAG,"Receipt radio result %d",result);}
}
void LoraApiNode::loop(){
 finish_tx();
 if(is_failed()||tx_.busy())return;
 uint32_t now=millis();
 // A receipt takes priority over new telemetry. Never transmit from the receive callback.
 if(command_receipt_pending_&&int32_t(now-command_receipt_due_)>=0){
  if(!tx_.ready(radio_)){if(uint32_t(now-command_receipt_due_)>8000u){command_receipt_pending_=false;ESP_LOGW(TAG,"Command receipt radio unavailable");}return;}
  if(!budget_.reserve(now,command_receipt_.size())){command_receipt_pending_=false;ESP_LOGW(TAG,"Command receipt duty budget exhausted");return;}
  if(tx_.start(radio_,command_receipt_)){command_receipt_pending_=false;tx_kind_=TxKind::CommandReceipt;finish_tx();}else command_receipt_due_=now+100;
  return;
 }
 if(receipt_pending_&&int32_t(now-receipt_due_)>=0){
  if(!tx_.ready(radio_)){if(uint32_t(now-receipt_due_)>8000u){receipt_pending_=false;ESP_LOGW(TAG,"Receipt radio unavailable");}return;}
  if(!budget_.reserve(now,receipt_packet_.size())){receipt_pending_=false;ESP_LOGW(TAG,"Receipt duty budget exhausted");return;}
  if(tx_.start(radio_,receipt_packet_)){receipt_pending_=false;tx_kind_=TxKind::Receipt;finish_tx();}else receipt_due_=now+100;
  return;
 }
 if(receipt_pending_||command_receipt_pending_)return;
 if(waiting_&&int32_t(now-ack_deadline_)>=0){waiting_=false;if(retry_<2){++retry_;part_=0;sending_=true;next_part_=now+retry_jitter(mac_,boot_,seq_,retry_);ESP_LOGW(TAG,"Snapshot %u ACK timeout; retry %u",unsigned(seq_),retry_);}else {ESP_LOGW(TAG,"Snapshot %u unacknowledged; next transmission includes descriptor",unsigned(seq_));force_full_=true;next_snapshot_=now+15000;}}
 if(!sending_&&!waiting_&&!receipt_pending_&&!command_receipt_pending_&&int32_t(now-next_snapshot_)>=0){
  next_snapshot_=now+interval_*1000u;if(seq_==UINT32_MAX){mark_failed();return;}++seq_;retry_=0;receipt_packet_.clear();
  // Read ESPHome sensor states once per snapshot; stale GNSS fixes are not valid positions.
  for(size_t i=0;i<sources_.size();i++){
   auto &f=snapshot_.fields[i];f.value=sources_[i]->has_state()?sources_[i]->state:NAN;
   bool position=f.id=="latitude"||f.id=="longitude"||f.id=="altitude"||f.id=="speed"||f.id=="course";
   bool gps_live=rmc_seen_&&uint32_t(now-last_rmc_)<5000;
   if((position&&(!gps_live||!fix_valid_))||((f.id=="satellites"||f.id=="hdop")&&!gps_live))f.value=NAN;
  }
  // Full descriptors bootstrap or repair the gateway cache; compact frames reuse its schema.
  if(!(force_full_||seq_%10==1?encode_modern(snapshot_,payload_):encode_values(snapshot_,payload_))){ESP_LOGE(TAG,"Snapshot too large or invalid");return;}
  part_=0;count_=(payload_.size()+CHUNK-1)/CHUNK;sending_=true;next_part_=now;
 }
 if(!sending_||int32_t(now-next_part_)<0)return;
 if(!tx_.ready(radio_)){if(uint32_t(now-next_part_)>8000u){sending_=false;force_full_=true;next_snapshot_=now+15000;ESP_LOGW(TAG,"Snapshot deferred: radio unavailable");}return;}
 size_t off=part_*CHUNK,len=std::min(CHUNK,payload_.size()-off);Header h{mac_,boot_,seq_,uint8_t(part_),uint8_t(count_)};Bytes packet;
 if(!seal(key_,h,payload_.data()+off,len,packet)){ESP_LOGE(TAG,"Encryption failed");sending_=false;return;}
 if(!budget_.reserve(now,packet.size())){ESP_LOGW(TAG,"Snapshot duty budget exhausted");sending_=false;return;}
 if(tx_.start(radio_,packet)){tx_kind_=TxKind::Snapshot;finish_tx();}else next_part_=now+100;
}
void LoraApiNode::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Node 0.4.2: %s (%u numeric sensors), snapshot every %us, acknowledged; TX cap %d dBm, hardware ceiling %u dBm, duty budget %u ms/h",snapshot_.name.c_str(),unsigned(sources_.size()),unsigned(interval_),max_power_,unsigned(hardware_max_),unsigned(budget_.limit_ms));ESP_LOGCONFIG(TAG,"TX backend: %s; durable airtime",RadioTx::mode());}
}
