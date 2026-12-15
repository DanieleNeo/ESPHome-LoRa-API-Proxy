#pragma once
#include "ota_boot.h"
#include "ota_flash_esp32.h"
#if __has_include("sdkconfig.h")
#include "sdkconfig.h"
#endif
namespace esphome::lora_api_wire::ota {
// Application-controlled rollback is a build-time as well as a runtime gate.
// A compatible physical bootloader must separately be installed and qualified.
inline constexpr bool esp32_boot_config_compatible(){
#if (defined(CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK) && CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK) || (defined(CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_ON_STARTUP) && CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_ON_STARTUP)
  return false;
#elif defined(CONFIG_BOOTLOADER_APP_ROLLBACK)
 #if CONFIG_BOOTLOADER_APP_ROLLBACK && defined(CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP) && CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP
  return true;
 #else
  return false;
 #endif
#elif defined(CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE) && CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
  return true;
#else
  return false;
#endif
}
class Esp32BootBackend {
 public:
 explicit Esp32BootBackend(bool exclusive):exclusive_(exclusive){}
 bool exclusive_policy()const{return exclusive_&&esp32_boot_config_compatible();}
 uint32_t running()const{return address(esp_ota_get_running_partition());}
 uint32_t selected()const{return address(esp_ota_get_boot_partition());}
 uint32_t next()const{return address(esp_ota_get_next_update_partition(nullptr));}
 uint32_t capacity(uint32_t addr)const{auto *p=partition(addr);return p?p->size:0;}
 ImageState state(uint32_t addr)const{auto *p=partition(addr);esp_ota_img_states_t s{};if(!p||esp_ota_get_state_partition(p,&s)!=ESP_OK)return ImageState::Other;
  return s==ESP_OTA_IMG_VALID?ImageState::Confirmed:s==ESP_OTA_IMG_PENDING_VERIFY?ImageState::Pending:ImageState::Other;}
 bool rollback_ready()const{return exclusive_policy()&&esp_ota_check_rollback_is_possible();}
 bool select(uint32_t addr){auto *p=partition(addr);return exclusive_policy()&&p&&addr==next()&&addr!=running()&&selected()==running()&&esp_ota_set_boot_partition(p)==ESP_OK;}
 bool confirm(){return exclusive_policy()&&state(running())==ImageState::Pending&&esp_ota_mark_app_valid_cancel_rollback()==ESP_OK;}
 bool rollback(){return state(running())==ImageState::Pending&&esp_ota_mark_app_invalid_rollback_and_reboot()==ESP_OK;}
 LoadCheckpoint load(BootRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_boot",NVS_READONLY,&h)!=ESP_OK&&nvs_open("lap_ota_boot",NVS_READWRITE,&h)!=ESP_OK)return LoadCheckpoint::Error;
  size_t len=r.size();auto e=nvs_get_blob(h,"journal",r.data(),&len);nvs_close(h);return e==ESP_ERR_NVS_NOT_FOUND?LoadCheckpoint::Missing:e==ESP_OK&&len==r.size()?LoadCheckpoint::Present:LoadCheckpoint::Error;}
 bool save(const BootRecord &r){nvs_handle_t h;if(nvs_open("lap_ota_boot",NVS_READWRITE,&h)!=ESP_OK)return false;auto e=nvs_set_blob(h,"journal",r.data(),r.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);return e==ESP_OK;}
 template<class Crypto> bool staged(const SignedManifest &m,Crypto &c){Esp32OtaStorage s;Checkpoint ck{};Digest id{},expected{};uint32_t off=0;Manifest decoded{};
  return decode(m.data(),m.size(),decoded)&&s.open()&&s.load(ck)==LoadCheckpoint::Present&&decode_checkpoint(ck,id,off)&&off==decoded.image_size&&c.sha256(m.data(),BODY_SIZE,expected)&&id==expected;}
 // Clear only the exact completed checkpoint, after bootloader confirmation.
 // Missing is success (including recovery from ambiguous erase/commit).
 template<class Crypto> bool retire_stage(const BootJournal &j,Crypto &c){
  if(running()!=j.candidate||selected()!=running()||state(running())!=ImageState::Confirmed)return false;
  nvs_handle_t h;if(nvs_open("lap_ota_stage",NVS_READWRITE,&h)!=ESP_OK)return false;
  Esp32OtaStorage::Record r{};size_t len=r.size();auto e=nvs_get_blob(h,"checkpoint",r.data(),&len);
  if(e==ESP_ERR_NVS_NOT_FOUND){nvs_close(h);return true;}
  auto *p=partition(j.candidate);Manifest m{};Checkpoint ck{};Digest id{},expected{};uint32_t off=0;
  bool ok=e==ESP_OK&&len==r.size()&&p&&r[0]=='L'&&r[1]=='A'&&r[2]=='S'&&r[3]=='1'&&read_le(r.data()+4,4)==j.stable&&read_le(r.data()+8,4)==j.candidate&&read_le(r.data()+12,4)==p->size&&read_le(r.data()+16,4)==uint32_t(p->subtype)&&read_le(r.data()+64,4)==checkpoint_crc(r.data(),64);
  if(ok){std::copy_n(r.begin()+20,ck.size(),ck.begin());ok=decode_checkpoint(ck,id,off)&&decode(j.pending.data(),j.pending.size(),m)&&off==m.image_size&&c.sha256(j.pending.data(),BODY_SIZE,expected)&&id==expected;}
  if(ok){e=nvs_erase_key(h,"checkpoint");if(e==ESP_OK)e=nvs_commit(h);ok=e==ESP_OK;}
  nvs_close(h);return ok;
 }
 bool hash(uint32_t addr,uint32_t len,Digest &out)const{auto *p=partition(addr);if(!p||!len||len>p->size)return false;
  mbedtls_md_context_t ctx;mbedtls_md_init(&ctx);auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);bool ok=md&&mbedtls_md_setup(&ctx,md,0)==0&&mbedtls_md_starts(&ctx)==0;
  std::array<uint8_t,512> buf{};for(uint32_t off=0;ok&&off<len;){auto n=std::min<size_t>(buf.size(),len-off);ok=esp_partition_read(p,off,buf.data(),n)==ESP_OK&&mbedtls_md_update(&ctx,buf.data(),n)==0;off+=uint32_t(n);}
  Digest d{};ok=ok&&mbedtls_md_finish(&ctx,d.data())==0;mbedtls_md_free(&ctx);if(ok)out=d;return ok;
 }
 private:
 static uint32_t address(const esp_partition_t *p){return p?p->address:0;}
 static const esp_partition_t *partition(uint32_t addr){if(!addr)return nullptr;for(auto *p:{esp_ota_get_running_partition(),esp_ota_get_boot_partition(),esp_ota_get_next_update_partition(nullptr)})if(p&&p->type==ESP_PARTITION_TYPE_APP&&p->address==addr)return p;
  for(unsigned i=0;i<16;++i){auto *p=esp_partition_find_first(ESP_PARTITION_TYPE_APP,static_cast<esp_partition_subtype_t>(unsigned(ESP_PARTITION_SUBTYPE_APP_OTA_0)+i),nullptr);if(p&&p->address==addr)return p;}return nullptr;}
 bool exclusive_;
};
}
