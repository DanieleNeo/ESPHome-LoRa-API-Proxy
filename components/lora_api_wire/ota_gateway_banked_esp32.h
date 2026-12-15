#pragma once
#include "ota_bundle_esp32.h"
#include "ota_gateway_esp32.h"
#include "ota_network_mailbox.h"
namespace esphome::lora_api_wire::ota {
// Explicit composition; the opt-in ESPHome gateway lifecycle owns this object.
// Construct with gateway lifetime. Only gateway thread may call attach,
// provision, owner or upload. Network task may touch ONLY mailbox. Policy resolver
// returns trusted current target policy with stable board string storage.
// No new permissions on recovery. Never provision merely because NVS is lost.
template<class Gateway> class Esp32BankedGatewayOtaOwner {
 using Upload=BankBundleUpload<Esp32BundleBanks,NvsBundleSelector>;
 struct Open {Upload *u;auto operator()(const Policy &p,MbedTlsCrypto &c){return u->open(p,c);}};
 using Owner=GatewayOtaOwner<Gateway,NvsJobStore,NvsFastStore,Upload,Open,MbedTlsCrypto>;
 public:
 explicit Esp32BankedGatewayOtaOwner(Gateway &g):gateway_(g),upload_(banks_,selector_),owner(g,jobs_,fast_,upload_,Open{&upload_},crypto_),bridge_(mailbox,owner){}
 Esp32BankedGatewayOtaOwner(const Esp32BankedGatewayOtaOwner&)=delete;Esp32BankedGatewayOtaOwner& operator=(const Esp32BankedGatewayOtaOwner&)=delete;
 bool locate(){return !attached_&&banks_.locate();}
 bool provision_empty(bool authorized){return !attached_&&upload_.provision_empty(authorized);}
 bool attach(std::function<Policy()> policy,std::function<bool()> allowed,
             std::function<void()> before={},std::function<void()> after={}){
  if(attached_||!policy||!allowed||!upload_.recover()||!owner.recover())return false;
  attached_=gateway_.set_local_ota_tick([this,policy=std::move(policy),allowed=std::move(allowed),before=std::move(before),after=std::move(after)](uint32_t t){if(before)before();owner.tick(t);bridge_.poll(t,policy(),allowed());if(after)after();});return attached_;
 }
 bool can_select_policy(const Policy &p){return mailbox.snapshot().state==NetworkMailbox::State::Idle&&owner.can_select_policy(p,crypto_);}
 bool preerase_next_sector(bool authorized){return authorized&&mailbox.snapshot().state==NetworkMailbox::State::Idle&&owner.maintenance_idle()&&upload_.preerase_next_sector(true);}
 size_t prepared_bytes()const{return upload_.prepared_bytes();}
 size_t published_bytes()const{return upload_.published_bytes();}
 bool recover_storage(bool authorized){return authorized&&mailbox.snapshot().state==NetworkMailbox::State::Idle&&upload_.recover();}
 private:Gateway &gateway_;bool attached_=false;Esp32BundleBanks banks_;NvsBundleSelector selector_;Upload upload_;NvsJobStore jobs_;NvsFastStore fast_;MbedTlsCrypto crypto_;
 public:Owner owner;NetworkMailbox mailbox;
 private:NetworkMailboxOwner<Owner> bridge_;
};
}
