#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_device_boot.h"
using namespace esphome::lora_api_wire::ota;
struct Fake {
 BootRecord record{}; bool present=false,exclusive=true,ready=true,staged_ok=true,hash_ok=true;
 unsigned run=1,boot=1;ImageState state1=ImageState::Confirmed,state2=ImageState::Other;
 unsigned writes=0,selects=0,confirms=0,rollbacks=0,fail_write=0;bool ambiguous=false,fail_select=false,fail_confirm=false;
 Digest digest{};
 bool exclusive_policy()const{return exclusive;}bool rollback_ready()const{return ready;}
 uint32_t running()const{return run;}uint32_t selected()const{return boot;}uint32_t next()const{return run==1?2:1;}
 uint32_t capacity(uint32_t a)const{return a==1||a==2?16384:0;}
 ImageState state(uint32_t a)const{return a==1?state1:a==2?state2:ImageState::Other;}
 template<class C>bool retire_stage(const BootJournal&,C&){return true;}
 bool hash(uint32_t,uint32_t,Digest &out){out=digest;return hash_ok;}
 template<class C>bool staged(const SignedManifest&,C&){return staged_ok;}
 LoadCheckpoint load(BootRecord &r){r=record;return present?LoadCheckpoint::Present:LoadCheckpoint::Missing;}
 bool save(const BootRecord &r){++writes;bool ok=writes!=fail_write;if(ok||ambiguous){record=r;present=true;}return ok;}
 bool select(uint32_t a){++selects;if(!fail_select||ambiguous)boot=a;return !fail_select;}
 bool confirm(){++confirms;if(!fail_confirm||ambiguous)state2=ImageState::Confirmed;return !fail_confirm;}
 bool rollback(){++rollbacks;boot=run=1;state2=ImageState::Other;return true;}
 void restart(){run=boot;state2=ImageState::Pending;}
 BootJournal get(){BootJournal j;assert(decode_boot(record,j));return j;}
};
struct Radio {
 bool ready=true,connected=false,active=false;uint64_t association=0,challenge=0;BootProof proof{};unsigned begins=0,ends=0;
 bool boot_activation_ready(){return ready;}
 uint64_t boot_health_association(){return connected&&active?association:0;}
 bool begin_boot_health(const Manifest&,uint64_t c){++begins;if(!connected||active)return false;active=true;challenge=c;return true;}
 BootProof poll_boot_health(){return active&&connected?proof:BootProof{};}
 void end_boot_health(){++ends;active=false;}
};
int main(int argc,char **argv){assert(argc==4);auto raw=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);SignedManifest m{};assert(raw.size()==m.size());std::copy(raw.begin(),raw.end(),m.begin());OpenSslCrypto c;Policy p{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,0,true};std::copy(pub.begin(),pub.end(),p.public_key.begin());Digest d{};assert(c.sha256(image.data(),image.size(),d));
 using Manager=BootManager<Fake,OpenSslCrypto>;using R=BootResult;
 auto setup=[&](Fake&f,OtaOwnership&o){f.digest=d;Manager b(f,c,o);assert(b.open(p,0,1)==R::Missing);assert(b.provision(p,41)==R::Stable);};
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);auto invalid=m;invalid.back()^=1;assert(b.activate(p,invalid)==R::Rejected);f.staged_ok=false;assert(b.activate(p,m)==R::Rejected);f.staged_ok=true;f.hash_ok=false;assert(b.activate(p,m)==R::Rejected);f.hash_ok=true;f.exclusive=false;assert(b.activate(p,m)==R::Blocked);f.exclusive=true;{auto l=o.acquire(OtaOwnership::Kind::Packed);assert(b.activate(p,m)==R::Blocked);}assert(!f.selects);assert(b.activate(p,m)==R::Armed);assert(f.get().floor==41);assert(b.open(p,0,1)==R::Armed);f.restart();assert(b.open(p,100,1234)==R::AwaitingHealth);assert(!o.acquire(OtaOwnership::Kind::Raw));assert(b.tick(101,false,9,{1234,9})==R::AwaitingHealth);assert(b.tick(102,true,9,{1,9})==R::AwaitingHealth);assert(b.tick(103,true,9,{1234,8})==R::AwaitingHealth);assert(b.tick(104,true,9,{1234,9})==R::Confirmed);assert(f.get().floor==42&&f.get().installed==m&&f.get().stable==2&&f.confirms==1);assert(b.open(p,0,1)==R::Stable);assert(b.activate(p,m)==R::Rejected);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.check_staged(p,m)&&!f.selects);f.staged_ok=false;assert(!b.check_staged(p,m));f.staged_ok=true;f.hash_ok=false;assert(!b.check_staged(p,m));f.hash_ok=true;{auto l=o.acquire(OtaOwnership::Kind::Packed);assert(!b.check_staged(p,m));}auto stale=p;stale.installed_release=42;assert(!b.check_staged(stale,m));assert(!f.selects);}
 std::cout<<"PASS: staged recovery revalidates exact signed image, checkpoint, durable floor and ownership without selecting boot partition\n";
 std::cout<<"PASS: signed staged hash, exclusive ownership, fresh correlated health, confirmation and durable release floor\n";
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();uint32_t start=0xffffff00;assert(b.open(p,start,2)==R::AwaitingHealth);assert(b.tick(start+Manager::HEALTH_MS-1,true,1)==R::AwaitingHealth);assert(b.open(p,start+Manager::HEALTH_MS-1,99)==R::AwaitingHealth);assert(b.activate(p,m)==R::Blocked);assert(b.tick(start+Manager::HEALTH_MS,true,1,{2,1})==R::RollbackRequested);assert(b.open(p,0,3)==R::RolledBack);assert(f.get().floor==41&&f.rollbacks==1);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();f.hash_ok=false;assert(b.open(p,0,1)==R::RollbackRequested);assert(b.open(p,0,1)==R::RolledBack);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();f.state2=ImageState::Confirmed;assert(b.open(p,0,1)==R::Fault&&f.get().floor==41);}
 std::cout<<"PASS: timeout across rollover, corrupted candidate rollback, unexpected auto-confirm refused\n";
 for(bool amb:{false,true}){Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);f.fail_write=2;f.ambiguous=amb;assert(b.activate(p,m)==R::Fault&&!f.selects);f.fail_write=0;assert(b.open(p,0,1)==(amb?R::RolledBack:R::Stable));}
 for(bool amb:{false,true}){Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);f.fail_select=true;f.ambiguous=amb;assert(b.activate(p,m)==R::Fault);assert(b.open(p,0,1)==(amb?R::Armed:R::RolledBack));}
 for(bool amb:{false,true}){Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();assert(b.open(p,0,1)==R::AwaitingHealth);f.fail_write=3;f.ambiguous=amb;assert(b.tick(1,true,2,{1,2})==R::Fault&&!f.confirms);f.run=f.boot=1;f.state2=ImageState::Other;assert(b.open(p,0,3)==R::RolledBack&&f.get().floor==41);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();assert(b.open(p,0,1)==R::AwaitingHealth);f.fail_confirm=f.ambiguous=true;assert(b.tick(1,true,2,{1,2})==R::Fault);assert(f.get().phase==BootPhase::Approved&&f.get().floor==41);assert(b.open(p,0,3)==R::Confirmed&&f.get().floor==42);}
 for(bool amb:{false,true}){Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();assert(b.open(p,0,1)==R::AwaitingHealth);f.fail_write=4;f.ambiguous=amb;assert(b.tick(1,true,2,{1,2})==R::Fault);assert(b.open(p,0,3)==(amb?R::Stable:R::Confirmed));assert(f.get().floor==42&&f.confirms==1);}
 std::cout<<"PASS: journal/select/confirm/finalization ambiguous failures and reboot reconciliation\n";
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);auto r=f.record;for(size_t i=0;i<r.size();++i){auto bad=r;bad[i]^=1;BootJournal j;assert(!decode_boot(bad,j));}f.record[10]^=1;assert(b.open(p,0,1)==R::Fault&&b.provision(p,41)==R::Fault);}
 std::cout<<"PASS: all 412 single-byte journal changes rejected; no automatic floor reset\n";
 using Lifecycle=DeviceBootLifecycle<Manager,Radio>;
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);Radio radio;Lifecycle life(b,radio);unsigned restarts=0;
 assert(life.start(p,0,1)==R::Stable);assert(!life.activate(p,m,false,[&]{++restarts;}));radio.ready=false;assert(!life.activate(p,m,true,[&]{++restarts;}));radio.ready=true;
 {auto lease=o.acquire(OtaOwnership::Kind::Packed);assert(!life.activate(p,m,true,[&]{++restarts;}));}
 assert(life.activate(p,m,true,[&]{++restarts;f.restart();}));assert(restarts==1&&life.restart_requested());assert(!life.activate(p,m,true,[&]{++restarts;}));
 Manager b2(f,c,o);Lifecycle post(b2,radio);assert(post.start(p,100,999)==R::AwaitingHealth);assert(post.poll(101,true)==R::AwaitingHealth);
 radio.connected=true;radio.association=17;radio.proof={999,16};assert(post.poll(102,true)==R::AwaitingHealth);radio.proof={999,17};assert(post.poll(103,false)==R::AwaitingHealth);
 assert(post.poll(104,true)==R::Confirmed);assert(f.get().floor==42&&radio.ends==1&&!radio.active);assert(post.poll(105,true)==R::Confirmed&&f.confirms==1);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);assert(b.activate(p,m)==R::Armed);f.restart();Radio radio;Lifecycle life(b,radio);uint32_t t=0xffffff00;
 assert(life.start(p,t,222)==R::AwaitingHealth);assert(life.poll(t+100,true)==R::AwaitingHealth);assert(life.start(p,t+Manager::HEALTH_MS-1,333)==R::AwaitingHealth);
 assert(life.poll(t+Manager::HEALTH_MS,true)==R::RollbackRequested&&f.rollbacks==1&&radio.ends==1);}
 {Fake f;OtaOwnership o;setup(f,o);Manager b(f,c,o);Radio radio;Lifecycle life(b,radio);assert(life.start(p,0,1)==R::Stable);unsigned restarts=0;f.fail_select=true;f.ambiguous=true;
 assert(!life.activate(p,m,true,[&]{++restarts;})&&restarts==0&&life.state()==R::Fault);assert(!life.activate(p,m,true,[&]{++restarts;}));}
 std::cout<<"PASS: device lifecycle explicit restart, busy/lease gates, independent live association, local health, offline deadline and ambiguous activation fail closed\n";
}
