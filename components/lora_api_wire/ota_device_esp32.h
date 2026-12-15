#pragma once
#include "ota_boot_esp32.h"
#include "ota_running_image.h"
#include "ota_stage_receipt_nvs.h"
#include "ota_staging_runtime.h"
#include "ota_device_manager.h"
#include "ota_lzma_fixed.h"
namespace esphome::lora_api_wire::ota {
// Target composition; trusted local C++ only. No automatic provisioning or
// competing writer claim. Owner and Radio must live until reboot.
// Crypto=MbedTlsCrypto on target; a real target build remains mandatory.
template<class Radio,class Crypto> class Esp32DeviceOtaOwner {
 using Boot=BootManager<Esp32BootBackend,Crypto>;
 using Life=DeviceBootLifecycle<Boot,Radio>;
 using Stage=PackedStagingRuntime<Esp32OtaStorage,Crypto,Esp32RunningImage,FixedLzma>;
 using Device=DeviceOtaManager<Life,Radio,Stage,Crypto,NvsStageReceiptStore>;
 public:
 Esp32DeviceOtaOwner(Radio &radio,Crypto &crypto,bool exclusive,std::function<void()> restart)
  :radio_(radio),crypto_(crypto),backend_(exclusive),boot_(backend_,crypto_,ownership_),life_(boot_,radio_),
   stage_(std::make_shared<Stage>(storage_,crypto_,base_,decoder_,ownership_)),device_(life_,radio_,stage_,crypto_,receipt_,std::move(restart)){}
 Esp32DeviceOtaOwner(const Esp32DeviceOtaOwner&)=delete;Esp32DeviceOtaOwner& operator=(const Esp32DeviceOtaOwner&)=delete;
 // Explicit local provisioning authority only; never on ordinary boot.
 BootResult provision(const Policy &p,uint64_t floor,const SignedManifest &m={}){return attached_?BootResult::Blocked:boot_.provision(p,floor,m);}
 // Called after MAC/radio/NVS initialization. Caller supplies a fresh
 // unpredictable challenge and an actual essential-function probe.
 BootResult attach(const Policy &p,uint32_t now,uint64_t challenge,std::function<bool()> health){
  if(attached_||!p.enabled||!backend_.exclusive_policy()||!challenge||!health||p.board.empty()||p.board.size()>=board_.size()||!p.installed_release||p.public_key[0]!=4)return BootResult::Blocked;
  board_.fill(0);std::copy(p.board.begin(),p.board.end(),board_.begin());policy_=p;policy_.board=std::string_view(board_.data(),p.board.size());
  if(!radio_.set_local_boot_tick([this](uint32_t t){tick(t);}))return BootResult::Blocked;
  attached_=true;health_=std::move(health);auto result=device_.start(policy_,now,challenge);refresh_base();return result;
 }
 // Explicit local commissioning of a missing journal; never during startup.
 // The current lifecycle remains Missing until the caller performs a reboot.
 BootResult provision_missing(const SignedManifest &m={}){return attached_&&life_.state()==BootResult::Missing?boot_.provision(policy_,policy_.installed_release,m):BootResult::Blocked;}
 bool authorize_receive(uint32_t now,uint32_t duration,AirtimeMode mode,bool activate){return attached_&&device_.authorize_receive(now,duration,mode,activate);}
 bool authorize_recovery(uint32_t now){return attached_&&device_.authorize_recovery(now);}
 void stop(){if(attached_)device_.stop();}
 BootResult state()const{return life_.state();}
 uint32_t base_size()const{return base_.image_size();}
 private:
 void tick(uint32_t now){auto before=life_.state();device_.tick(now,before==BootResult::AwaitingHealth&&health_());if(before!=life_.state()&&life_.stable())refresh_base();}
 void refresh_base(){base_.clear();SignedManifest m{};if(!life_.installed(m))return;auto p=policy_;p.installed_release=life_.floor();Digest hash{};base_.identify(m.data(),m.size(),p,crypto_,hash);}
 Radio &radio_;Crypto &crypto_;OtaOwnership ownership_;Esp32BootBackend backend_;Boot boot_;Life life_;
 Esp32OtaStorage storage_;Esp32RunningImage base_;FixedLzma decoder_;NvsStageReceiptStore receipt_;std::shared_ptr<Stage> stage_;Device device_;
 std::array<char,32> board_{};Policy policy_{};std::function<bool()> health_;bool attached_=false;
};
}
