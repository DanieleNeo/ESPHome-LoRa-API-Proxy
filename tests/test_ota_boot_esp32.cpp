#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_device_esp32.h"
#include <cstring>
#include <map>
using namespace esphome::lora_api_wire::ota;
static constexpr size_t CAP=16384;
static const esp_partition_t a{0x10000,CAP,0,16,false},b{0x14000,CAP,0,17,false};
static const esp_partition_t *run=&a,*boot=&a;
static esp_ota_img_states_t sa=ESP_OTA_IMG_VALID,sb=ESP_OTA_IMG_INVALID;
static std::array<uint8_t,CAP> flash{};
static std::map<unsigned,std::vector<uint8_t>> records,pending;
static bool erase_commit_fault=false,erase_ambiguous=false;static unsigned selects=0,confirms=0;
const esp_partition_t *esp_ota_get_running_partition(){return run;}
const esp_partition_t *esp_ota_get_boot_partition(){return boot;}
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t*){return run==&a?&b:&a;}
const esp_partition_t *esp_partition_find_first(int,esp_partition_subtype_t s,const char*){return s==16?&a:s==17?&b:nullptr;}
int esp_ota_get_state_partition(const esp_partition_t*p,esp_ota_img_states_t*s){*s=p==&a?sa:sb;return ESP_OK;}
bool esp_ota_check_rollback_is_possible(){return run==&b&&sa==ESP_OTA_IMG_VALID;}
int esp_ota_set_boot_partition(const esp_partition_t*p){++selects;assert(p==&b&&run==&a);boot=p;sb=ESP_OTA_IMG_NEW;return ESP_OK;}
int esp_ota_mark_app_valid_cancel_rollback(){++confirms;assert(run==&b&&sb==ESP_OTA_IMG_PENDING_VERIFY);sb=ESP_OTA_IMG_VALID;return ESP_OK;}
int esp_ota_mark_app_invalid_rollback_and_reboot(){assert(run==&b);sb=ESP_OTA_IMG_INVALID;boot=run=&a;return ESP_OK;}
int esp_partition_erase_range(const esp_partition_t*p,size_t off,size_t n){assert(p==&b&&run!=p&&boot!=p&&off+n<=CAP);std::fill_n(flash.begin()+off,n,0xff);return ESP_OK;}
int esp_partition_write(const esp_partition_t*p,size_t off,const void*ptr,size_t n){assert(p==&b&&run!=p&&boot!=p&&off+n<=CAP);std::memcpy(flash.data()+off,ptr,n);return ESP_OK;}
int esp_partition_read(const esp_partition_t*p,size_t off,void*ptr,size_t n){assert(p==&b&&off+n<=CAP);std::memcpy(ptr,flash.data()+off,n);return ESP_OK;}
int nvs_open(const char*ns,int,nvs_handle_t*h){*h=std::strcmp(ns,"lap_ota_boot")==0?1:2;return ESP_OK;}
void nvs_close(nvs_handle_t h){pending.erase(h);}
int nvs_get_blob(nvs_handle_t h,const char*,void*p,size_t*n){auto it=records.find(h);if(it==records.end())return ESP_ERR_NVS_NOT_FOUND;if(*n<it->second.size())return ESP_FAIL;*n=it->second.size();std::memcpy(p,it->second.data(),*n);return ESP_OK;}
int nvs_set_blob(nvs_handle_t h,const char*,const void*p,size_t n){auto *q=static_cast<const uint8_t*>(p);pending[h].assign(q,q+n);return ESP_OK;}
int nvs_erase_key(nvs_handle_t h,const char*){if(!records.count(h))return ESP_ERR_NVS_NOT_FOUND;pending[h]={};return ESP_OK;}
int nvs_commit(nvs_handle_t h){auto &v=pending.at(h);if(v.empty()){if(!erase_commit_fault||erase_ambiguous)records.erase(h);return erase_commit_fault?ESP_FAIL:ESP_OK;}records[h]=v;return ESP_OK;}
struct TargetRadio {
 std::function<void(uint32_t)> tick;bool packed=false,report=false;
 bool set_local_boot_tick(std::function<void(uint32_t)> f){if(tick)return false;tick=std::move(f);return true;}
 bool packed_ota_active()const{return packed;}bool remote_activation_active()const{return false;}bool installed_report_active()const{return report;}
 void end_packed_ota(){packed=false;}void end_remote_activation(){}void end_installed_report(){report=false;}void end_boot_health(){}
 template<class S> bool begin_packed_ota(std::shared_ptr<S>,const Policy&,AirtimeMode,std::function<bool(const SignedManifest&,BootHealthIdentity&)>,std::function<void()>){packed=true;return true;}
 bool arm_remote_activation(const BootHealthIdentity&,std::function<void()>){return false;}bool arm_installed_report(const BootHealthIdentity&i){return report=i.valid();}
 bool boot_activation_ready(){return true;}uint64_t boot_health_association(){return 0;}bool begin_boot_health(const Manifest&,uint64_t){return false;}BootProof poll_boot_health(){return {};}
};
int main(int argc,char **argv){assert(argc==4);auto raw=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);SignedManifest m{};std::copy(raw.begin(),raw.end(),m.begin());OpenSslCrypto c;Policy p{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,CAP,true};std::copy(pub.begin(),pub.end(),p.public_key.begin());using R=BootResult;
 for(bool amb:{false,true}){records.clear();pending.clear();run=boot=&a;sa=ESP_OTA_IMG_VALID;sb=ESP_OTA_IMG_INVALID;OtaOwnership owner;Esp32BootBackend disabled(false),backend(true);assert(!disabled.exclusive_policy()&&backend.exclusive_policy());BootManager<Esp32BootBackend,OpenSslCrypto> bm(backend,c,owner);
  assert(bm.provision(p,41)==R::Stable);assert(bm.activate(p,m)==R::Rejected);
  Esp32OtaStorage s;TransferReceiver rx;assert(s.open()&&rx.begin(m.data(),m.size(),p,c,s)==TransferResult::Ok);for(size_t off=0;off<image.size();off+=128){auto r=rx.receive(off/128,image.data()+off,std::min<size_t>(128,image.size()-off),s);assert(r==TransferResult::Ok||r==TransferResult::BlockCommitted);}assert(rx.finish(s)==TransferResult::Verified);
  flash[0]^=1;assert(bm.activate(p,m)==R::Rejected);flash[0]^=1;assert(bm.activate(p,m)==R::Armed);assert(boot==&b&&run==&a);run=boot;sb=ESP_OTA_IMG_PENDING_VERIFY;assert(bm.open(p,0,17)==R::AwaitingHealth);erase_commit_fault=true;erase_ambiguous=amb;assert(bm.tick(1,true,2,{17,2})==R::Fault&&sb==ESP_OTA_IMG_VALID);erase_commit_fault=false;assert(bm.open(p,2,18)==R::Confirmed);assert(bm.journal().floor==42&&bm.journal().installed==m&&!records.count(2));assert(bm.open(p,3,19)==R::Stable);Esp32OtaStorage next;assert(next.open());Checkpoint ck{};assert(next.load(ck)==LoadCheckpoint::Missing);
 }
 {TargetRadio radio;Esp32DeviceOtaOwner<TargetRadio,OpenSslCrypto> owner(radio,c,true,[]{assert(false);});assert(owner.attach(p,0,1,[]{return true;})==R::Stable);assert(owner.base_size()==image.size());radio.tick(1);assert(radio.report);}
 records.clear();pending.clear();run=boot=&a;sa=ESP_OTA_IMG_VALID;sb=ESP_OTA_IMG_INVALID;
 {TargetRadio radio;Esp32DeviceOtaOwner<TargetRadio,OpenSslCrypto> owner(radio,c,false,[]{assert(false);});assert(owner.attach(p,0,1,[]{return true;})==R::Blocked&&!radio.tick);}
 {TargetRadio radio;Esp32DeviceOtaOwner<TargetRadio,OpenSslCrypto> owner(radio,c,true,[]{assert(false);});assert(owner.attach(p,0,0,[]{return true;})==R::Blocked&&!radio.tick);assert(owner.attach(p,0,1,[]{return true;})==R::Missing);assert(!owner.authorize_receive(0,1000,AirtimeMode::Normal,true));assert(owner.provision(p,41)==R::Blocked);assert(owner.provision_missing()==R::Stable);assert(!owner.authorize_receive(0,1000,AirtimeMode::Normal,true));}
 records.clear();pending.clear();
 {TargetRadio radio;Esp32DeviceOtaOwner<TargetRadio,OpenSslCrypto> owner(radio,c,true,[]{assert(false);});assert(owner.provision(p,41)==R::Stable);assert(owner.attach(p,0,1,[]{return true;})==R::Stable);assert(owner.base_size()==0&&!radio.packed);radio.tick(1);assert(!radio.packed);assert(owner.authorize_receive(2,1000,AirtimeMode::Normal,false));radio.tick(2);assert(radio.packed);radio.tick(1002);assert(!radio.packed);assert(owner.attach(p,1003,2,[]{return true;})==R::Blocked);}
 std::cout<<"PASS: target owner composition rejects unsafe config and missing floor, explicit provisioning, attaches once, no automatic receive, lease expiry\n";
 assert(selects==2&&confirms==2);std::cout<<"PASS: ESP32 boot adapter with real signed staging, rehash, pending verification and idempotent retirement; two ambiguous erase recovery paths\n";
}
