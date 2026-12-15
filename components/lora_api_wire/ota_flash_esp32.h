#pragma once
#include "ota_transfer.h"
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <nvs.h>
#include <mbedtls/md.h>

namespace esphome::lora_api_wire::ota {
// Staging only. The caller must own exclusive OTA access (including ESPHome's
// other OTA mechanisms), supply a trusted installed release floor and authorize
// the manifest before invoking TransferReceiver. No boot selection/reboot here.
class Esp32OtaStorage {
 public:
  using Record=std::array<uint8_t,68>;
  Esp32OtaStorage()=default;
  Esp32OtaStorage(const Esp32OtaStorage&)=delete;
  Esp32OtaStorage& operator=(const Esp32OtaStorage&)=delete;
  bool open(){
    ready_=loaded_=present_=written_=false;committed_=next_=0;id_={};
    running_=esp_ota_get_running_partition();slot_=esp_ota_get_next_update_partition(nullptr);
    if(!safe_slot())return false;
    ready_=true;return true;
  }
  uint32_t capacity()const{return ready_&&safe_slot()?slot_->size:0;}
  LoadCheckpoint load(Checkpoint &out){
    if(!ready_||!safe_slot())return LoadCheckpoint::Error;
    loaded_=present_=written_=false;committed_=next_=0;id_={};
    nvs_handle_t h;if(nvs_open("lap_ota_stage",NVS_READONLY,&h)!=ESP_OK){
      // A new namespace may not exist. Open RW to distinguish missing key
      // from unavailable NVS; no data is written by this operation.
      if(nvs_open("lap_ota_stage",NVS_READWRITE,&h)!=ESP_OK)return LoadCheckpoint::Error;
    }
    Record r{};size_t len=r.size();auto e=nvs_get_blob(h,"checkpoint",r.data(),&len);nvs_close(h);
    if(e==ESP_ERR_NVS_NOT_FOUND){loaded_=true;return LoadCheckpoint::Missing;}
    if(e!=ESP_OK||len!=r.size()||!record_matches(r))return LoadCheckpoint::Error;
    Checkpoint c{};std::copy_n(r.begin()+20,c.size(),c.begin());
    if(!decode_checkpoint(c,id_,committed_)||committed_>slot_->size)return LoadCheckpoint::Error;
    out=c;present_=loaded_=true;return LoadCheckpoint::Present;
  }
  bool save(const Checkpoint &c){
    Digest id{};uint32_t off=0;
    if(!ready_||!safe_slot()||!loaded_||!decode_checkpoint(c,id,off)||off>slot_->size)return fail();
    if(present_?(!written_||id!=id_||off!=next_):off!=0)return fail();
    Record r{};r[0]='L';r[1]='A';r[2]='S';r[3]='1';put_u32(r.data()+4,running_->address);put_u32(r.data()+8,slot_->address);
    put_u32(r.data()+12,slot_->size);put_u32(r.data()+16,uint32_t(slot_->subtype));
    std::copy(c.begin(),c.end(),r.begin()+20);put_u32(r.data()+64,checkpoint_crc(r.data(),64));
    nvs_handle_t h;if(nvs_open("lap_ota_stage",NVS_READWRITE,&h)!=ESP_OK)return fail();
    auto e=nvs_set_blob(h,"checkpoint",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
    if(e!=ESP_OK)return fail();
    id_=id;committed_=off;present_=true;written_=false;return true;
  }
  bool write_block(uint32_t off,const uint8_t *p,size_t n){
    if(!ready_||!safe_slot()||!loaded_||!present_||written_||!p||!n||n>BLOCK_SIZE||off!=committed_||off%BLOCK_SIZE||!range(off,BLOCK_SIZE))return fail();
    if(esp_partition_erase_range(slot_,off,BLOCK_SIZE)!=ESP_OK)return fail();
    // esp_partition_write supports encrypted partitions; encrypted offsets
    // and lengths must be multiples of 16. Pad only the final short tail.
    const size_t main=n&~size_t(15);
    if(main&&esp_partition_write(slot_,off,p,main)!=ESP_OK)return fail();
    if(main!=n){alignas(16) std::array<uint8_t,16> tail{};tail.fill(0xff);std::copy_n(p+main,n-main,tail.begin());
      if(esp_partition_write(slot_,off+main,tail.data(),tail.size())!=ESP_OK)return fail();}
    std::array<uint8_t,256> check{};
    for(size_t pos=0;pos<n;){const size_t len=std::min(check.size(),n-pos);
      if(!safe_slot()||esp_partition_read(slot_,off+pos,check.data(),len)!=ESP_OK||!std::equal(check.begin(),check.begin()+len,p+pos))return fail();
      pos+=len;}
    next_=off+uint32_t(n);written_=true;return true;
  }
  bool read(uint32_t off,uint8_t *p,size_t n){return ready_&&safe_slot()&&p&&range(off,n)&&esp_partition_read(slot_,off,p,n)==ESP_OK;}
  bool hash_image(uint32_t n,Digest &d){
    if(!ready_||!loaded_||!present_||written_||!n||n!=committed_||!safe_slot())return false;
    mbedtls_md_context_t ctx;mbedtls_md_init(&ctx);const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    bool ok=md&&mbedtls_md_setup(&ctx,md,0)==0&&mbedtls_md_starts(&ctx)==0;
    std::array<uint8_t,512> buf{};uint32_t off=0;
    while(ok&&off<n){const size_t len=std::min<size_t>(buf.size(),n-off);ok=read(off,buf.data(),len)&&mbedtls_md_update(&ctx,buf.data(),len)==0;off+=uint32_t(len);}
    Digest tmp{};ok=ok&&mbedtls_md_finish(&ctx,tmp.data())==0;mbedtls_md_free(&ctx);if(ok)d=tmp;return ok;
  }
 private:
  static bool same(const esp_partition_t *a,const esp_partition_t *b){return a&&b&&a->address==b->address&&a->size==b->size&&a->type==b->type&&a->subtype==b->subtype;}
  bool safe_slot()const{
    const auto *running=esp_ota_get_running_partition(),*boot=esp_ota_get_boot_partition(),*next=esp_ota_get_next_update_partition(nullptr);
    return same(running_,running)&&same(running_,boot)&&same(slot_,next)&&slot_->type==ESP_PARTITION_TYPE_APP&&
      unsigned(slot_->subtype)>=unsigned(ESP_PARTITION_SUBTYPE_APP_OTA_0)&&unsigned(slot_->subtype)<unsigned(ESP_PARTITION_SUBTYPE_APP_OTA_0)+16u&&
      slot_->size>=BLOCK_SIZE&&slot_->size%BLOCK_SIZE==0&&slot_->address%BLOCK_SIZE==0&&
      (uint64_t(slot_->address)+slot_->size<=running_->address||uint64_t(running_->address)+running_->size<=slot_->address);
  }
  bool range(uint32_t off,size_t n)const{return off<=slot_->size&&n<=slot_->size-off;}
  bool record_matches(const Record &r)const{return r[0]=='L'&&r[1]=='A'&&r[2]=='S'&&r[3]=='1'&&read_le(r.data()+4,4)==running_->address&&
    read_le(r.data()+8,4)==slot_->address&&read_le(r.data()+12,4)==slot_->size&&read_le(r.data()+16,4)==uint32_t(slot_->subtype)&&read_le(r.data()+64,4)==checkpoint_crc(r.data(),64);}
  bool fail(){ready_=false;return false;}
  const esp_partition_t *running_=nullptr,*slot_=nullptr;Digest id_{};uint32_t committed_=0,next_=0;
  bool ready_=false,loaded_=false,present_=false,written_=false;
};
}
