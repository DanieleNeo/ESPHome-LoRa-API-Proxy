#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_device_manager.h"
using namespace esphome::lora_api_wire::ota;
struct FakeLife {
 BootResult state_=BootResult::Stable;bool confirm_next=false;bool candidate_ok=true;uint64_t release=41;unsigned checks=0,activations=0;SignedManifest expected{};
 BootResult start(const Policy&,uint32_t,uint64_t){return state_;}BootResult poll(uint32_t,bool){if(confirm_next){confirm_next=false;state_=BootResult::Confirmed;}return state_;}BootResult state()const{return state_;}
 bool stable()const{return state_==BootResult::Stable||state_==BootResult::Confirmed||state_==BootResult::RolledBack;}
 uint64_t floor()const{return release;}
 bool installed(SignedManifest &m){if(state_!=BootResult::Confirmed)return false;m=expected;return true;}
 bool check_staged(const Policy &p,const SignedManifest &m){++checks;return candidate_ok&&m==expected&&p.installed_release==release;}
 bool activate(const Policy &p,const SignedManifest &m,bool consent,std::function<void()> restart){if(!consent||!check_staged(p,m))return false;++activations;state_=BootResult::Armed;restart();return true;}
};
struct Stage{};
struct FakeRadio {
 bool packed=false,permit=false,report=false,ready=true;unsigned starts=0;uint64_t floor=0;
 std::function<bool(const SignedManifest&,BootHealthIdentity&)> verify;std::function<void()> action;
 bool packed_ota_active()const{return packed;}bool remote_activation_active()const{return permit;}bool installed_report_active()const{return report;}
 void end_packed_ota(){packed=false;permit=false;verify={};action={};}void end_remote_activation(){permit=false;action={};}void end_installed_report(){report=false;}
 bool begin_packed_ota(std::shared_ptr<Stage>,const Policy &p,AirtimeMode,std::function<bool(const SignedManifest&,BootHealthIdentity&)> v,std::function<void()> a){if(!ready||packed)return false;floor=p.installed_release;packed=true;++starts;verify=std::move(v);action=std::move(a);return true;}
 bool arm_remote_activation(const BootHealthIdentity &i,std::function<void()> a){if(!ready||permit||!i.valid())return false;permit=true;action=std::move(a);return true;}
 bool arm_installed_report(const BootHealthIdentity&i){return report=ready&&i.valid();}
 bool finish(const SignedManifest&m){BootHealthIdentity i{};auto v=verify;if(!v||!v(m,i)){end_packed_ota();return false;}permit=bool(action);return i.valid();}
 void activate(){assert(permit);auto a=std::move(action);end_packed_ota();a();}
};
struct Store {StageReceipt record{};bool present=false,fail=false,ambiguous=false;unsigned saves=0;
 LoadCheckpoint load(StageReceipt &r){r=record;return present?LoadCheckpoint::Present:LoadCheckpoint::Missing;}
 bool save(const StageReceipt &r){++saves;if(!fail||ambiguous){record=r;present=true;}return !fail;}
};
int main(int argc,char **argv){assert(argc==2);auto raw=read(argv[1]);assert(raw.size()==MANIFEST_SIZE);SignedManifest m{};std::copy(raw.begin(),raw.end(),m.begin());OpenSslCrypto c;Policy p{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},40,16384,true};auto stage=std::make_shared<Stage>();
 using Device=DeviceOtaManager<FakeLife,FakeRadio,Stage,OpenSslCrypto,Store>;
 {FakeLife life;life.expected=m;FakeRadio radio;Store s;unsigned resets=0;Device d(life,radio,stage,c,s,[&]{++resets;});assert(d.start(p,0,1)==BootResult::Stable);
 assert(!d.authorize_receive(0,0,AirtimeMode::Normal,true));assert(!d.authorize_receive(0,Device::MAX_RECEIVE_MS+1,AirtimeMode::Normal,true));d.tick(1,true);assert(!radio.packed);
 const uint32_t t=0xffffff00;assert(d.authorize_receive(t,600,AirtimeMode::Normal,true));radio.ready=false;d.tick(t,true);assert(!radio.packed);radio.ready=true;d.tick(t+10,true);assert(radio.packed&&radio.floor==41);
 radio.end_packed_ota();d.tick(t+20,true);assert(radio.packed&&radio.starts==2);assert(radio.finish(m)&&s.saves==1&&radio.permit&&d.verified());assert(radio.finish(m)&&s.saves==1);d.tick(t+600,true);assert(!radio.packed&&!radio.permit&&!resets);assert(d.authorize_recovery(t+601));d.tick(t+602,true);assert(radio.permit);radio.activate();assert(resets==1&&life.activations==1);}
 std::cout<<"PASS: bounded explicit receive lease, rollover, reassociation, durable verified receipt before permit, duplicate FINISH no extra writes, explicit recovery and one restart\n";
 for(bool amb:{false,true}){FakeLife life;life.expected=m;FakeRadio radio;Store s;s.fail=true;s.ambiguous=amb;Device d(life,radio,stage,c,s,[]{assert(false);});assert(d.start(p,0,1)==BootResult::Stable);assert(d.authorize_receive(0,1000,AirtimeMode::Normal,true));d.tick(0,true);assert(!radio.finish(m)&&!radio.permit&&d.fault());d.tick(1,true);d.tick(2,true);assert(!radio.packed&&radio.starts==1);s.fail=false;
  if(amb){life.candidate_ok=false;assert(!d.authorize_recovery(3));life.candidate_ok=true;assert(d.authorize_recovery(4));d.tick(5,true);assert(radio.permit);d.stop();assert(!radio.permit);}else assert(!d.authorize_recovery(3));}
 std::cout<<"PASS: missing/ambiguous receipt commits suppress VERIFIED and activation; recovery revalidates staged bytes and floor\n";
 {FakeLife life;life.expected=m;FakeRadio radio;Store s;Device d(life,radio,stage,c,s,[]{assert(false);});assert(d.start(p,0,1)==BootResult::Stable);assert(d.authorize_receive(0,1000,AirtimeMode::Normal,false));d.tick(0,true);assert(radio.finish(m)&&!radio.permit);d.stop();s.record[5]^=1;assert(!d.authorize_recovery(2));life.state_=BootResult::AwaitingHealth;d.tick(3,true);life.confirm_next=true;d.tick(4,true);assert(radio.report);d.tick(4+Device::REPORT_MS,true);assert(!radio.report);}
 std::cout<<"PASS: receive-only mode cannot activate; corrupt receipt refused; bounded automatic installed report after confirmation\n";
}
