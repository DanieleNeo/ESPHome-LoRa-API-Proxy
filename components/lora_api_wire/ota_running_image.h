#pragma once
#include "ota_manifest.h"
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <mbedtls/md.h>
namespace esphome::lora_api_wire::ota {
// Exact identity from the currently running APP partition. The length must
// come from trusted installed-image metadata (not the whole partition, nor
// a remote version string). If metadata is absent, do not offer delta.
class Esp32RunningImage {
 public:
 void clear(){part_=nullptr;size_=0;}
 bool open(uint32_t size){
  part_=esp_ota_get_running_partition();size_=0;
  if(!part_||part_->type!=ESP_PARTITION_TYPE_APP||!size||size>part_->size)return false;
  size_=size;return true;
 }
 // The caller supplies the durably trusted installed release, board and
 // public key. Authenticate the installed manifest and read the actual bytes.
 template<class Crypto> bool identify(const uint8_t *manifest,size_t len,const Policy &installed,Crypto &crypto,Digest &out){
  size_=0;part_=nullptr;Manifest m;auto *running=esp_ota_get_running_partition();
  if(!installed.enabled||!installed.installed_release||!running)return false;
  auto p=installed;p.installed_release=installed.installed_release-1;p.inactive_capacity=running->size;
  if(authorize(manifest,len,p,crypto,m)!=Result::Ok||m.release!=installed.installed_release||!open(m.image_size))return false;
  Digest actual{};if(!hash_image(m.image_size,actual)||actual!=m.image_sha256){size_=0;part_=nullptr;return false;}
  out=actual;return true;
 }
 uint32_t image_size()const{return valid()?size_:0;}
 bool read(uint32_t off,uint8_t *p,size_t n)const{return valid()&&p&&off<=size_&&n<=size_-off&&esp_partition_read(part_,off,p,n)==ESP_OK;}
 bool hash_image(uint32_t n,Digest &out)const{
  if(!n||n!=image_size())return false;
  mbedtls_md_context_t ctx;mbedtls_md_init(&ctx);auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  bool ok=md&&mbedtls_md_setup(&ctx,md,0)==0&&mbedtls_md_starts(&ctx)==0;
  std::array<uint8_t,512> buf{};uint32_t off=0;
  while(ok&&off<n){auto len=std::min<size_t>(buf.size(),n-off);ok=read(off,buf.data(),len)&&mbedtls_md_update(&ctx,buf.data(),len)==0;off+=uint32_t(len);}
  Digest tmp{};ok=ok&&valid()&&mbedtls_md_finish(&ctx,tmp.data())==0;mbedtls_md_free(&ctx);if(ok)out=tmp;return ok;
 }
 private:
 bool valid()const{auto *p=esp_ota_get_running_partition();return size_&&part_&&p&&p->address==part_->address&&p->size==part_->size&&p->type==part_->type&&p->subtype==part_->subtype;}
 const esp_partition_t *part_=nullptr;uint32_t size_=0;
};
}
