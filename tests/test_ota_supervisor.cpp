#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_upload_posix.h"
#include "../components/lora_api_wire/ota_service.h"
#include "../components/lora_api_wire/ota_activation.h"
#include "../components/lora_api_wire/ota_gateway_owner.h"
#include <filesystem>
#ifdef LAP_NOISE_REAL_HOST_TEST
#include "ota_noise_real_reference.h"
#endif
#include <openssl/hmac.h>
void mbedtls_gcm_init(mbedtls_gcm_context *c){*c={};}void mbedtls_gcm_free(mbedtls_gcm_context*){}
int mbedtls_gcm_setkey(mbedtls_gcm_context *c,int,const uint8_t *k,unsigned bits){if(bits!=256)return -1;std::copy_n(k,32,c->key.begin());return 0;}
int mbedtls_gcm_crypt_and_tag(mbedtls_gcm_context *c,int,size_t len,const uint8_t *nonce,size_t nl,const uint8_t *aad,size_t al,const uint8_t *in,uint8_t *out,size_t tl,uint8_t *tag){
 auto *ctx=EVP_CIPHER_CTX_new();int n=0,m=0;bool ok=ctx&&EVP_EncryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,nullptr,nullptr)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_IVLEN,int(nl),nullptr)&&EVP_EncryptInit_ex(ctx,nullptr,nullptr,c->key.data(),nonce)&&EVP_EncryptUpdate(ctx,nullptr,&n,aad,int(al))&&EVP_EncryptUpdate(ctx,out,&n,in,int(len))&&EVP_EncryptFinal_ex(ctx,out+n,&m)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,int(tl),tag);EVP_CIPHER_CTX_free(ctx);return ok?0:-1;
}
int mbedtls_gcm_auth_decrypt(mbedtls_gcm_context *c,size_t len,const uint8_t *nonce,size_t nl,const uint8_t *aad,size_t al,const uint8_t *tag,size_t tl,const uint8_t *in,uint8_t *out){
 auto *ctx=EVP_CIPHER_CTX_new();int n=0,m=0;bool ok=ctx&&EVP_DecryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,nullptr,nullptr)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_IVLEN,int(nl),nullptr)&&EVP_DecryptInit_ex(ctx,nullptr,nullptr,c->key.data(),nonce)&&EVP_DecryptUpdate(ctx,nullptr,&n,aad,int(al))&&EVP_DecryptUpdate(ctx,out,&n,in,int(len))&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,int(tl),const_cast<uint8_t*>(tag))&&EVP_DecryptFinal_ex(ctx,out+n,&m)>0;EVP_CIPHER_CTX_free(ctx);return ok?0:-1;
}
const mbedtls_md_info_t* mbedtls_md_info_from_type(int){static mbedtls_md_info_t info;return &info;}
int mbedtls_md_hmac(const mbedtls_md_info_t*,const uint8_t *k,size_t kl,const uint8_t *in,size_t il,uint8_t *out){unsigned n=0;return HMAC(EVP_sha256(),k,int(kl),in,il,out,&n)&&n==32?0:-1;}

using namespace esphome::lora_api_wire::ota;
struct Gateway {
 esphome::lora_api_wire::Phy phy{},candidate{};bool moving=false,online=true,fast_allowed=true;
 auto active_phy()const{return phy;}bool migrating()const{return moving;}bool ota_migration_ready()const{return online&&!moving;}bool ota_migration_verified()const{return !moving;}
 bool fast_profile_eligible(const esphome::lora_api_wire::Phy &p)const{return fast_allowed&&p.khz==869525&&p.valid();}
 bool request_profile(const esphome::lora_api_wire::Phy &p){if(moving||!online)return false;candidate=p;moving=true;return true;}
 void complete(){assert(moving);phy=candidate;moving=false;}
 LocalJobState s=LocalJobState::Idle;uint32_t committed=0;unsigned starts=0,ends=0,health_starts=0,health_ends=0;bool reject=false,health=false;
 bool query=false,report=false;BootHealthIdentity expected{};
 bool request_installed(unsigned,const Manifest&,const BootHealthIdentity &i,uint64_t nonce){if(query||!nonce)return false;query=true;report=false;expected=i;return true;}
 bool consume_installed(const BootHealthIdentity &i){if(!query||!report||!(i==expected))return false;query=false;report=false;return true;}
 bool installed_query_active()const{return query;}
 void end_installed(){query=false;report=false;}
 bool request_boot_health(unsigned,const Manifest&,std::function<bool()> ready){if(health||!ready)return false;health=true;++health_starts;return true;}
 bool request_remote_activation(unsigned slot,const Manifest &m,const BootHealthIdentity &i,uint64_t nonce,std::function<bool()> ready){return nonce&&i.valid()&&request_boot_health(slot,m,std::move(ready));}
 void end_boot_health(){health=false;++health_ends;}
 template<class C> bool begin_packed_ota(unsigned,std::shared_ptr<const FirmwareBundle>,C&,uint32_t,const Digest&,AirtimeMode){if(reject)return false;++starts;s=LocalJobState::Running;return true;}
 LocalJobState packed_ota_state(){return s;}uint32_t packed_ota_committed(){return committed;}void end_packed_ota(){++ends;s=LocalJobState::Paused;}
};
struct FaultStore {JobRecord r{};bool present=false,fail=false,ambiguous=false;JobLoad load(JobRecord &out){if(!present)return JobLoad::Missing;out=r;return JobLoad::Present;}bool save(const JobRecord &x){if(fail&&!ambiguous)return false;r=x;present=true;return !fail;}};
struct FastStore {FastRecord record{};bool present=false;JobLoad load(FastRecord &r){if(!present)return JobLoad::Missing;r=record;return JobLoad::Present;}bool save(const FastRecord &r){record=r;present=true;return true;}};
int main(int argc,char **argv){
 assert(argc==5);auto bytes=read(argv[1]),pub=read(argv[2]);std::string dir=argv[3],path=dir+"/published.bundle",jp=dir+"/job";OpenSslCrypto crypto;
 Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,1024*1024,true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
#ifdef LAP_NOISE_REAL_HOST_TEST
 if(std::string(argv[4]).rfind("noise:",0)==0){
  const auto port=std::stoi(std::string(argv[4]).substr(6));assert(port>0&&port<=65535);
  PosixBundleUpload uploader(path,2*1024*1024);FaultStore job;Gateway gateway;OtaSupervisor supervisor(job,gateway);
  auto opener=[&](const Policy &p,OpenSslCrypto &c){return FirmwareBundle::open(FilePackageSource::open(path.c_str(),2*1024*1024),p,c);};
  OtaService service(supervisor,uploader,opener,crypto);assert(service.recover());NetworkUploadIngress ingress(service);
  ota_noise_real_test::serve(ingress,policy,dir,uint16_t(port));assert(read(path.c_str())==bytes&&gateway.starts==0&&service.state()==SupervisorState::Empty);
  std::cout<<"PASS: actual gateway Noise responder, signed package publication and unchanged job state\n";return 0;
 }
#endif
 PosixBundleUpload upload(path,2*1024*1024);auto publish=[&](const std::vector<uint8_t>& b,const Policy &p){assert(upload.begin(b.size(),true));for(size_t i=0;i<b.size();i+=113)assert(upload.append(i,b.data()+i,std::min(size_t(113),b.size()-i)));return upload.finish(p,crypto);};
 assert(!upload.begin(bytes.size(),false)&&!upload.begin(3*1024*1024,true));assert(upload.begin(bytes.size(),true));assert(!upload.append(1,bytes.data(),1));assert(!std::filesystem::exists(path));assert(publish(bytes,policy));assert(read(path.c_str())==bytes);
 auto pinned=FirmwareBundle::open(FilePackageSource::open(path.c_str(),2*1024*1024),policy,crypto);assert(pinned);
 {
  Gateway g;FaultStore job;FastStore fast;PosixBundleUpload u(path,2*1024*1024);Digest empty{};
  auto opener=[&](const Policy &p,OpenSslCrypto &c){return FirmwareBundle::open(FilePackageSource::open(path.c_str(),2*1024*1024),p,c);};
  GatewayOtaOwner owner(g,job,fast,u,opener,crypto);assert(!owner.connect(1,0,true)&&owner.recover());
  auto other=policy;other.target[5]=2;assert(owner.can_select_policy(other,crypto)&&owner.maintenance_idle());
  assert(owner.connect(19,0,true)&&!owner.can_select_policy(other,crypto)&&!owner.maintenance_idle());owner.disconnect();
  assert(!owner.prepare(policy,0,empty,AirtimeMode::Laboratory,true));assert(owner.prepare(policy,0,empty,AirtimeMode::Fast,true));
  assert(owner.can_select_policy(policy,crypto)&&!owner.can_select_policy(other,crypto)&&!owner.maintenance_idle());
  auto wrong_floor=policy;wrong_floor.installed_release=42;assert(!owner.can_select_policy(wrong_floor,crypto));
  assert(!owner.start(0,policy,0,true)&&!owner.enter_fast(0,100,false));assert(owner.enter_fast(0,100,true));
  assert(!owner.start(0,policy,1,true));g.complete();owner.tick(2);assert(owner.fast_state()==FastState::Ready&&owner.start(0,policy,2,true));
  owner.tick(100);assert(owner.state()==SupervisorState::Pending&&g.moving);g.complete();owner.tick(101);assert(owner.fast_state()==FastState::Idle&&!owner.start(0,policy,102,true));
  assert(owner.enter_fast(103,100,true));g.complete();owner.tick(104);assert(owner.start(0,policy,104,true));
  g.s=LocalJobState::Verified;g.committed=pinned->target().image_size;owner.tick(105);assert(owner.state()==SupervisorState::Staged);
  assert(owner.arm_activation(0,policy,1,106,true,[]{return true;})&&g.health);assert(owner.finish_fast(107,true));owner.tick(107);assert(!g.health&&g.moving);g.complete();owner.tick(108);
  assert(owner.fast_state()==FastState::Idle&&owner.can_select_policy(policy,crypto)&&!owner.can_select_policy(other,crypto));
  assert(owner.arm_activation(0,policy,8,109,true,[]{return true;})&&owner.local_operation_active());
  auto persisted=job.r;owner.release_local_operations();assert(!g.health&&!owner.local_operation_active()&&owner.state()==SupervisorState::Staged&&job.r==persisted);
  assert(owner.begin_reconcile(0,policy,9,109,true));owner.release_local_operations();assert(!g.query&&!owner.local_operation_active()&&job.r==persisted);
  assert(owner.begin_reconcile(0,policy,2,109,true));assert(!owner.can_select_policy(policy,crypto));g.report=true;assert(owner.poll_reconcile(policy,110,true));assert(owner.state()==SupervisorState::Confirmed);
  uint32_t base_n=0;Digest base_digest{};assert(!owner.confirmed_base(other,base_n,base_digest));assert(owner.confirmed_base(policy,base_n,base_digest)&&base_n==pinned->target().image_size&&base_digest==pinned->target().image_sha256);
  assert(owner.prepare(policy,0,empty,AirtimeMode::Fast,true));assert(!owner.confirmed_base(policy,base_n,base_digest));assert(owner.enter_fast(111,100,true));assert(owner.cancel(true));owner.tick(112);assert(owner.fast_state()==FastState::Returning&&g.moving);g.complete();owner.tick(113);assert(g.moving);g.complete();owner.tick(114);assert(owner.fast_state()==FastState::Idle&&owner.state()==SupervisorState::Cancelled);
  assert(owner.connect(5,115,true));owner.quiesce();assert(!owner.connect(6,116,true)&&!owner.prepare(policy,0,empty,AirtimeMode::Normal,true));assert(owner.state()==SupervisorState::Cancelled&&owner.recover()&&owner.connect(7,117,true));owner.disconnect();
  std::cout<<"PASS: explicit release of activation and reconcile routes retains the durable STAGED journal\n";
  std::cout<<"PASS: local target policy switch only at idle or exact signed pending/staged recovery, no active session/health/reconciliation\n";
  std::cout<<"PASS: shutdown quiesces ingress and volatile authority without changing durable cancellation state\n";

  std::cout<<"PASS: serialized gateway owner, FAST start gate, expiry pause and fresh lease, return revokes activation, normal-channel reconciliation\n";
 }

 auto bad=bytes;bad[16+128]^=1;assert(!publish(bad,policy));assert(read(path.c_str())==bytes);auto denied=policy;denied.installed_release=42;assert(!publish(bytes,denied));assert(upload.begin(bytes.size(),true));assert(upload.append(0,bytes.data(),100));assert(!upload.finish(policy,crypto));assert(read(path.c_str())==bytes);assert(publish(bytes,policy));
 std::cout<<"PASS: bounded streaming upload, unauthorized/oversize/offset/truncated/signature/rollback rejection; atomic publication retains old file\n";
 PosixJobStore store(jp);Gateway gw;Digest empty{};OtaSupervisor<PosixJobStore,Gateway> a(store,gw);assert(a.recover()&&a.state()==SupervisorState::Empty);assert(!a.prepare(pinned,policy,crypto,0,empty,AirtimeMode::Normal,false));assert(a.prepare(pinned,policy,crypto,0,empty,AirtimeMode::Fast,true));assert(gw.starts==0);assert(!a.start(0,pinned,policy,crypto,false));assert(a.start(0,pinned,policy,crypto,true));a.pause();assert(a.state()==SupervisorState::Pending);
 OtaSupervisor<PosixJobStore,Gateway> b(store,gw);assert(b.recover()&&b.state()==SupervisorState::Pending&&gw.starts==1);assert(!b.start(0,pinned,denied,crypto,true));assert(b.start(0,pinned,policy,crypto,true));gw.s=LocalJobState::Verified;gw.committed=pinned->target().image_size-1;b.poll();assert(b.state()==SupervisorState::Pending);assert(b.start(0,pinned,policy,crypto,true));gw.s=LocalJobState::Verified;gw.committed=pinned->target().image_size;b.poll();assert(b.state()==SupervisorState::Staged);OtaSupervisor<PosixJobStore,Gateway> c(store,gw);assert(c.recover()&&c.state()==SupervisorState::Staged);assert(!c.start(0,pinned,policy,crypto,true));assert(!c.arm_staged_health(0,policy,crypto,false,[]{return true;})&&!c.arm_staged_health(0,denied,crypto,true,[]{return true;}));assert(c.arm_staged_health(0,policy,crypto,true,[]{return true;})&&gw.health);assert(c.recover()&&!gw.health&&gw.health_ends==1);assert(c.arm_staged_health(0,policy,crypto,true,[]{return true;}));assert(c.cancel(true)&&c.state()==SupervisorState::Cancelled&&!gw.health&&gw.health_ends==2);assert(!c.arm_staged_health(0,policy,crypto,true,[]{return true;}));
 std::cout<<"PASS: exact staged manifest and fresh policy authorization, recovery/cancel revoke boot health\n";
 auto rec=read(jp.c_str());assert(rec.size()==240);for(size_t i=0;i<rec.size();++i){JobRecord r{};std::copy(rec.begin(),rec.end(),r.begin());r[i]^=1;JobJournal j;assert(!decode_job(r,j));}
 std::cout<<"PASS: persistent intent, explicit resume, policy recheck, exact final progress, staged/cancelled recovery, 240 corrupt journal bytes rejected\n";
 FaultStore fault;Gateway g;OtaSupervisor<FaultStore,Gateway> f(fault,g);assert(f.recover());fault.fail=true;fault.ambiguous=true;assert(!f.prepare(pinned,policy,crypto,0,empty,AirtimeMode::Normal,true)&&g.starts==0&&f.state()==SupervisorState::Blocked);fault.fail=false;assert(f.recover()&&f.state()==SupervisorState::Pending);assert(f.start(0,pinned,policy,crypto,true));g.s=LocalJobState::Verified;g.committed=pinned->target().image_size;fault.fail=true;fault.ambiguous=false;f.poll();assert(f.state()==SupervisorState::Blocked);fault.fail=false;assert(f.recover()&&f.state()==SupervisorState::Pending);assert(f.start(0,pinned,policy,crypto,true));g.s=LocalJobState::Verified;g.committed=pinned->target().image_size;fault.fail=true;fault.ambiguous=true;f.poll();assert(f.state()==SupervisorState::Blocked);fault.fail=false;assert(f.recover()&&f.state()==SupervisorState::Staged);
 std::cout<<"PASS: ambiguous intent/staged commits block execution until journal reread\n";
 // Transport-neutral service: unique authenticated connection, fixed local path,
 // bounded chunk and time limits, explicit job transitions and cancellation.
 std::string service_path=dir+"/service.bundle";PosixBundleUpload ingress(service_path,2*1024*1024);FaultStore service_store;Gateway service_gw;OtaSupervisor<FaultStore,Gateway> svc_supervisor(service_store,service_gw);
 auto opener=[&](const Policy &p,OpenSslCrypto &c){return FirmwareBundle::open(FilePackageSource::open(service_path.c_str(),2*1024*1024),p,c);};
 OtaService service(svc_supervisor,ingress,opener,crypto);assert(service.recover());
 assert(!service.begin_upload(0,bytes.size(),0,true)&&!service.begin_upload(1,bytes.size(),0,false));
 assert(service.begin_upload(1,bytes.size(),UINT32_MAX-100,true));assert(!service.begin_upload(2,bytes.size(),0,true));assert(!service.append(2,0,bytes.data(),100,0,true));assert(service.uploading());service.disconnect(2);assert(service.uploading());
 service.tick(30000);assert(!service.uploading()&&!std::filesystem::exists(service_path));
 assert(service.begin_upload(1,bytes.size(),0,true));assert(!service.append(1,0,bytes.data(),100,1,false)&&!service.uploading());
 assert(service.begin_upload(1,bytes.size(),2,true));assert(!service.append(1,1,bytes.data(),1,3,true)&&!service.uploading());
 assert(service.begin_upload(1,bytes.size(),4,true));service.disconnect(1);assert(!service.uploading());
 assert(service.begin_upload(1,bytes.size(),5,true));assert(!service.finish_upload(2,policy,6,true)&&service.uploading());
 assert(!service.prepare(policy,0,empty,AirtimeMode::Normal,true));
 for(size_t pos=0;pos<bytes.size();pos+=113)assert(service.append(1,pos,bytes.data()+pos,std::min(size_t(113),bytes.size()-pos),7,true));
 assert(service.finish_upload(1,policy,8,true)&&read(service_path.c_str())==bytes);
 assert(service.begin_upload(1,bytes.size(),9,true));assert(!service.append(1,0,bytes.data(),4097,9,true)&&!service.uploading());assert(read(service_path.c_str())==bytes);
 assert(service.begin_upload(1,100000,100,true));for(unsigned n=0;n<30;++n)assert(service.append(1,n,bytes.data(),1,100+n*20000,true));service.tick(600100);assert(!service.uploading()&&read(service_path.c_str())==bytes);
 assert(service.prepare(policy,0,empty,AirtimeMode::Normal,true));assert(!service.begin_upload(1,bytes.size(),10,true));assert(service.start(0,policy,true));assert(service.pause(true));assert(service.start(0,policy,true));service_gw.s=LocalJobState::Verified;service_gw.committed=pinned->target().image_size;service.tick(11);assert(service.state()==SupervisorState::Staged);
 assert(!service.begin_upload(1,bytes.size(),12,true));
 assert(!service.arm_activation(0,policy,0,true,[]{return true;})&&!service.arm_activation(0,policy,1,false,[]{return true;})&&!service.arm_activation(0,denied,1,true,[]{return true;}));
 assert(service.arm_activation(0,policy,1,true,[]{return true;})&&service_gw.health);assert(service.recover()&&!service_gw.health&&service.state()==SupervisorState::Staged);
 assert(!service.begin_reconcile(0,policy,0,true)&&!service.begin_reconcile(0,policy,100,false));assert(service.begin_reconcile(0,policy,100,true));assert(!service.poll_reconcile(policy,true));service_gw.report=true;assert(!service.poll_reconcile(policy,false)&&!service_gw.query);assert(service.begin_reconcile(0,policy,101,true));service_gw.report=true;service_store.fail=true;service_store.ambiguous=true;assert(!service.poll_reconcile(policy,true)&&service.state()==SupervisorState::Blocked);service_store.fail=false;assert(service.recover()&&service.state()==SupervisorState::Confirmed);
 assert(service.begin_upload(1,bytes.size(),13,true));service.disconnect(1);
 std::cout<<"PASS: serialized service, caller isolation, authorization revocation, rollover expiry, disconnect, upload/job exclusion, exact confirmed reconciliation and ambiguous commit recovery\n";
 // A real encrypted report is not equivalent to a health response, and it
 // must match the pending query in the same authenticated session.
 using esphome::lora_api_wire::Mac;using esphome::lora_api_wire::Key;using esphome::lora_api_wire::Bytes;
 Mac gateway_mac{2,0,0,0,0,2};Key down{},up{};down.fill(17);up.fill(31);
 auto gs=std::make_shared<OtaSecureFrame>(gateway_mac,policy.target,5,6,down,up,true);OtaSecureFrame ns(policy.target,gateway_mac,6,5,up,down,false);
 BootHealthIdentity ident{};assert(installed_identity(pinned->manifest(),crypto,ident));InstalledClient client;assert(client.begin(gs,ident,777,0));Bytes request,reply;OtaMessage q,r,decoded;assert(client.prepare(0,request)&&ns.receive(request,q));auto wrong=ident;wrong.digest[0]^=1;assert(!installed_response(q,wrong,r));assert(installed_response(q,ident,r));assert(ns.send(r,reply)&&gs->receive(reply,decoded));assert(client.accept(*gs,decoded,1));assert(!gs->receive(reply,decoded));assert(!client.consume(wrong,2)&&client.consume(ident,2)&&!client.consume(ident,2));
 assert(client.begin(gs,ident,888,3)&&client.prepare(3,request)&&ns.receive(request,q));assert(installed_response(q,ident,r)&&ns.send(r,reply)&&gs->receive(reply,decoded));assert(!client.accept(*gs,decoded,120003));client.reset();
 std::cout<<"PASS: real AEAD installed report, manifest digest mismatch, replay, one-shot consumption and deadline\n";
 ActivationPermit permit;OtaMessage act;assert(make_activation(ident,99,gs->reserve_query(),act));assert(gs->send(act,request)&&ns.receive(request,decoded));assert(!permit.accept(decoded,0));
 assert(permit.arm(wrong,0)&&!permit.accept(decoded,0));permit.reset();assert(permit.arm(ident,UINT32_MAX-10));assert(permit.accept(decoded,5)&&permit.pending()&&!permit.accept(decoded,6));assert(!ns.receive(request,decoded));
 permit.reset();assert(permit.arm(ident,UINT32_MAX-10)&&!permit.live(59989)&&!permit.accept(act,59989));permit.reset();assert(permit.arm(ident,0));
 assert(!make_activation(ident,0,1,act)&&!make_activation(ident,1,0,act));assert(make_activation(ident,99,gs->reserve_query(),act)&&gs->send(act,request));request.back()^=1;assert(!ns.receive(request,decoded));assert(!permit.pending());
 assert(make_activation(ident,99,gs->reserve_query(),act)&&!ns.send(act,reply));
 std::cout<<"PASS: activation permit, signed identity, explicit arm, expiry across rollover, one-shot intent, AEAD replay/tamper and direction, supervisor recovery revokes authorization\n";

}
