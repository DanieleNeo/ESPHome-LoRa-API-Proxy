#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_staging_runtime.h"
#include "../components/lora_api_wire/ota_send_runtime.h"
#include "../components/lora_api_wire/ota_rx_route.h"
#include "../components/lora_api_wire/ota_lzma_fixed.h"
#include "../components/lora_api_wire/ota_secure_frame.h"
#include "../components/lora_api_wire/ota_airtime.h"
#include "../components/lora_api_wire/ota_credentials.h"
#include <openssl/hmac.h>
#include <map>
using namespace esphome::lora_api_wire;
// Same host-only NVS and AES-GCM adapter contracts as test_rc1.cpp / sim/transport.cpp.
static bool fail_commit=false, fail_write=false, fail_open=false;
static std::map<std::string,Bytes> durable, staged;
static std::string ns;
int nvs_open(const char *n,int,nvs_handle_t *h){if(fail_open)return ESP_FAIL;ns=n;staged.clear();*h=1;return ESP_OK;}
int nvs_get_blob(nvs_handle_t,const char *k,void *v,size_t *len){auto it=durable.find(ns+"/"+k);if(it==durable.end())return ESP_ERR_NVS_NOT_FOUND;if(*len<it->second.size())return ESP_FAIL;*len=it->second.size();std::memcpy(v,it->second.data(),*len);return ESP_OK;}
int nvs_set_blob(nvs_handle_t,const char *k,const void *v,size_t len){if(fail_write)return ESP_FAIL;auto p=static_cast<const uint8_t*>(v);staged[ns+"/"+k]=Bytes(p,p+len);return ESP_OK;}
int nvs_get_u32(nvs_handle_t h,const char *k,uint32_t *v){uint8_t b[4];size_t n=4;auto e=nvs_get_blob(h,k,b,&n);if(e==ESP_OK){if(n!=4)return ESP_FAIL;*v=get32(b);}return e;}
int nvs_set_u32(nvs_handle_t h,const char *k,uint32_t v){Bytes b;put32(b,v);return nvs_set_blob(h,k,b.data(),b.size());}
int nvs_commit(nvs_handle_t){if(fail_commit)return ESP_FAIL;for(auto &p:staged)durable[p.first]=p.second;staged.clear();return ESP_OK;}
void nvs_close(nvs_handle_t){staged.clear();}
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
struct Store {
  std::vector<uint8_t> data;
  Checkpoint cp{};bool present=false;
  bool load_error=false,write_error=false,save_error=false,save_then_error=false,read_error=false,hash_error=false;
  unsigned writes=0,saves=0;
  explicit Store(size_t n):data(n,0xff){}
  bool open(){return true;}
  uint32_t capacity()const{return uint32_t(data.size());}
  uint32_t image_size()const{return uint32_t(data.size());}
  LoadCheckpoint load(Checkpoint &out){if(load_error)return LoadCheckpoint::Error;if(!present)return LoadCheckpoint::Missing;out=cp;return LoadCheckpoint::Present;}
  bool save(const Checkpoint &c){++saves;if(save_error)return false;cp=c;present=true;return !save_then_error;}
  bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&n<=BLOCK_SIZE&&off+n<=data.size());++writes;if(write_error){std::copy_n(p,n/2,data.begin()+off);return false;}std::copy_n(p,n,data.begin()+off);return true;}
  bool read(uint32_t off,uint8_t *p,size_t n){if(read_error)return false;assert(off+n<=data.size());std::copy_n(data.data()+off,n,p);return true;}
  bool hash_image(uint32_t n,Digest &d){if(hash_error)return false;assert(n<=data.size());return OpenSslCrypto{}.sha256(data.data(),n,d);}
};
// A test-only source that simulates a filesystem read failure after indexing.
struct FailingSource final:PackageSource {
 explicit FailingSource(const Bytes &b):bytes(b){}const Bytes &bytes;bool fail=false;
 size_t size()const override{return bytes.size();}
 bool read(size_t off,uint8_t *p,size_t n)const override{if(fail||off>size()||n>size()-off)return false;std::copy_n(bytes.data()+off,n,p);return true;}
};
int main(int argc,char **argv){
 assert(argc==8);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]),old=read(argv[4]),delta_bytes=read(argv[5]),full_bytes=read(argv[6]);OpenSslCrypto crypto;
 Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
 UpdatePackage delta,full;assert(delta.open(delta_bytes,image.size())&&full.open(full_bytes,image.size()));
 Digest base_hash{};assert(crypto.sha256(old.data(),old.size(),base_hash));assert(choose_package(full,delta,old.size(),base_hash)==&delta);assert(choose_package(full,delta,old.size(),Digest{})==&full);
 auto bundle=FirmwareBundle::open(FilePackageSource::open(argv[7],3*1024*1024),policy,crypto);assert(bundle&&bundle->target().image_size==image.size()&&bundle->select(old.size(),base_hash).base_size()==old.size()&&!bundle->select(0,Digest{}).base_size());
 auto denied=policy;denied.installed_release=42;assert(!FirmwareBundle::open(FilePackageSource::open(argv[7],3*1024*1024),denied,crypto));assert(!FilePackageSource::open(argv[7],100));
 auto path=std::string(argv[7])+".bad";auto bytes=read(argv[7]);bytes[16+128]^=1;{std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());}assert(!FirmwareBundle::open(FilePackageSource::open(path.c_str(),3*1024*1024),policy,crypto));
 // Pin the open source across atomic publication; a new opener sees a different file.
 #ifndef _WIN32
 assert(std::rename(path.c_str(),argv[7])==0);assert(!FirmwareBundle::open(FilePackageSource::open(argv[7],3*1024*1024),policy,crypto));
 #endif
 std::cout<<"PASS: persistent bundle index, signed manifest admission, size cap, fallback selection and pinned source across atomic replacement; record index entry "<<sizeof(UpdateRecord)<<" bytes\n";
 {auto fault=std::make_shared<FailingSource>(delta_bytes);UpdatePackage pkg;assert(pkg.open(fault,image.size()));PackedSendEndpoint s;assert(s.begin(manifest.data(),manifest.size(),crypto,pkg));OtaMessage m;for(int i=0;i<4;++i)assert(s.next(m)&&s.transmitted());OtaMessage status{};status.op=OtaOp::Status;status.id=m.id;status.request=m.request;status.status=OtaStatus::Active;assert(s.accept(status));fault->fail=true;assert(!s.next(m)&&s.failed()&&!s.done()&&s.committed()==0);}
 std::cout<<"PASS: indexed source read failure halts sender without logical progress\n";
 auto bad=delta_bytes;bad.push_back(0);UpdatePackage invalid;assert(!invalid.open(bad,image.size()));bad=delta_bytes;bad[52]=255;assert(!invalid.open(bad,image.size()));
 for(size_t n=0;n<48;++n){Bytes truncated(delta_bytes.begin(),delta_bytes.begin()+n);assert(!invalid.open(truncated,image.size()));}
 Mac gw{2,0,0,0,0,2},node=policy.target;
 // Individual OTA root is separate from network credentials, and every
 // authenticated association (even within one boot) derives fresh keys.
 Key root{},individual{},wrong_key{};root.fill(1);individual.fill(2);wrong_key.fill(3);
 Association bound;Header req{node,1,7,0,1,DISCOVERY_VERSION},off{gw,1,9,0,1,DISCOVERY_VERSION};
 assert(bound.derive(root,req,off,"home"));
 IndividualOtaSession secure_g,secure_n,other,shared;
 assert(!shared.bind(bound,root,root,true));
 assert(secure_g.bind(bound,individual,root,true)&&secure_n.bind(bound,individual,root,false)&&other.bind(bound,wrong_key,root,false));
 assert(!secure_g.bind(bound,individual,root,true));
 OtaMessage poll;poll.op=OtaOp::Poll;poll.id.fill(5);poll.request=1;Bytes sealed;OtaMessage got;
 assert(secure_g.get(bound)->send(poll,sealed)&&!other.get(bound)->receive(sealed,got));
 OtaSecureFrame network_only(node,gw,1,1,bound.up,bound.down,false);assert(!network_only.receive(sealed,got));
 assert(secure_n.get(bound)->receive(sealed,got)&&!secure_n.get(bound)->receive(sealed,got));
 Association newer;off.seq++;assert(newer.derive(root,req,off,"home"));
 assert(!secure_n.get(newer));IndividualOtaSession next;assert(next.bind(newer,individual,root,false)&&!next.get(newer)->receive(sealed,got));
 secure_n.retire();assert(!secure_n.get(bound)&&!secure_n.bind(newer,individual,root,false));
 OtaCredentialCatalog catalog;OtaNodeCredential node_credential;IndividualOtaSession catalog_g,catalog_n;
 assert(!catalog.bind(bound,root,catalog_g)&&!node_credential.bind(bound,root,catalog_n));
 catalog.set_mac_byte(0,0,node[0]);catalog.set_key_byte(0,0,individual[0]);assert(!catalog.valid(root));
 for(unsigned i=0;i<node.size();++i)catalog.set_mac_byte(0,i,node[i]);
 for(unsigned i=0;i<individual.size();++i){catalog.set_key_byte(0,i,individual[i]);node_credential.set_key_byte(i,individual[i]);}
 assert(catalog.valid(root)&&catalog.bind(bound,root,catalog_g)&&node_credential.bind(bound,root,catalog_n));
 uint64_t challenge1=0,challenge2=0,repeat=0;
 assert(node_credential.boot_challenge(node,1,root,challenge1)&&node_credential.boot_challenge(node,2,root,challenge2)&&challenge1!=challenge2);
 assert(node_credential.boot_challenge(node,1,root,repeat)&&repeat==challenge1);
 assert(!node_credential.boot_challenge(node,0,root,repeat)&&repeat==0);
 assert(!node_credential.boot_challenge(node,1,individual,repeat)&&repeat==0);
 OtaNodeCredential empty_credential;assert(!empty_credential.boot_challenge(node,1,root,repeat));
 std::cout<<"PASS: individual-key domain-separated challenge on committed epoch, distinct epochs, missing/shared root rejection\n";

 // The previous two endpoints above are test-only with this same identity;
 // use a new handshake before sending, to avoid creating two nonce streams.
 for(unsigned i=0;i<node.size();++i)catalog.set_mac_byte(1,i,node[i]);
 for(unsigned i=0;i<wrong_key.size();++i)catalog.set_key_byte(1,i,wrong_key[i]);
 assert(!catalog.valid(root));
 std::cout<<"PASS: per-node OTA root, shared-root isolation, association sequence binding, wrong key and replay rejected\n";
 Store storage(image.size()),base(old.size());base.data=old;FixedLzma dec;std::mt19937 rng(807);unsigned frames=0,drops=0,replays=0;uint64_t airtime=0;Phy phy{};phy.khz=869525;phy.sf=7;
 auto run=[&](uint32_t epoch,const UpdatePackage &package,Store &dst,Store &src,bool interrupt,bool reject){
  Association session;Header r{node,epoch,1,0,1,DISCOVERY_VERSION},o{gw,epoch,1,0,1,DISCOVERY_VERSION};assert(session.derive(root,r,o,"home"));
  LocalOtaRxRoute g_route,n_route;PackedSendRuntime sender;OtaOwnership owner;PackedStagingRuntime<Store,OpenSslCrypto,Store,FixedLzma> rx(dst,crypto,src,dec,owner);
  Bytes response;StageRx result=StageRx::Ignored;bool accepted=false;
  auto gh=[&](OtaSecureFrame &a,const OtaMessage &m){accepted=sender.accept_authenticated(a,m);};
  auto nh=[&](OtaSecureFrame &b,const OtaMessage &m){result=rx.receive_authenticated(b,m,response);};
  auto g_bind=[&](auto &s){return s.bind(session,individual,root,true);};auto n_bind=[&](auto &s){return s.bind(session,individual,root,false);};
  auto a=g_route.arm(session,phy,gh,g_bind),b=n_route.arm(session,phy,nh,n_bind);assert(a&&b);{auto external=owner.acquire(OtaOwnership::Kind::OtherOta);assert(external&&!rx.arm(*b,policy));}Bytes probe;assert(rx.receive({},probe)==StageRx::Ignored&&rx.arm(*b,policy)&&!rx.arm(*b,policy));{auto other=owner.acquire(OtaOwnership::Kind::OtherOta);assert(!other);}
  if(epoch==1||epoch==2||epoch==4)assert(sender.arm_bundle(*a,bundle,crypto,epoch==4?0:old.size(),base_hash));else assert(sender.arm(*a,manifest.data(),manifest.size(),crypto,package));
  const auto *initial=sender.prepare();assert(initial);auto abandoned=*initial;assert(sender.complete(false));const auto *fresh=sender.prepare();assert(fresh&&*fresh!=abandoned&&sender.committed()==0);
  for(unsigned steps=0;steps<200000&&!sender.done()&&!sender.failed();++steps){
   Bytes pkt,resp;const auto *prepared=sender.prepare();assert(prepared);pkt=*prepared;assert(sender.prepare()&&*sender.prepare()==pkt&&sender.complete(true)&&pkt.size()<=194);++frames;airtime+=phy_airtime_ms(pkt.size(),phy);auto corrupt=pkt;corrupt.back()^=1;assert(!n_route.receive(session,phy,corrupt));
   if(rng()%5==0){++drops;if(sender.waiting())sender.timeout();continue;}
   if(steps==50){n_route.disarm();assert(!n_route.armed()&&!n_route.receive(session,phy,pkt));assert(n_route.arm(session,phy,nh,n_bind)==b);}
   result=StageRx::Ignored;response.clear();assert(n_route.receive(session,phy,pkt));resp=response;assert(!n_route.receive(session,phy,pkt));++replays;
   assert(result==StageRx::Response||result==StageRx::Consumed);
   if(result==StageRx::Response){
    ++frames;if(rng()%5==0){++drops;sender.timeout();continue;}
    accepted=false;assert(g_route.receive(session,phy,resp)&&accepted&&!g_route.receive(session,phy,resp));++replays;
   }else if(sender.waiting())sender.timeout();
   if(interrupt&&sender.committed()>=BLOCK_SIZE){assert(!sender.done());return;}
  }
  if(reject){assert(sender.failed()&&!sender.done()&&dst.writes==0&&!dst.present);return;}
  assert(!interrupt&&sender.done()&&!sender.failed()&&sender.committed()==image.size()&&dst.data==image);
 };
 run(1,delta,storage,base,true,false);assert(storage.writes==1);run(2,delta,storage,base,false,false);assert(base.data==old&&storage.writes==(image.size()+BLOCK_SIZE-1)/BLOCK_SIZE);
 std::cout<<"PASS: authenticated RX routes + packed delta "<<image.size()<<" image bytes; "<<delta_bytes.size()<<" package bytes; "<<frames<<" frames; "<<drops<<" losses; "<<replays<<" replays; gateway SF7 airtime "<<airtime<<" ms; receiver size "<<sizeof(PackedReceiveEndpoint)<<" bytes; restart recovered\n";
 Store wrong(old.size()),fallback(image.size());wrong.data=old;wrong.data[0]^=1;run(3,delta,fallback,wrong,false,true);run(4,full,fallback,wrong,false,false);assert(wrong.data[0]!=old[0]);
 std::cout<<"PASS: wrong base rejected before checkpoint/write; authenticated full fallback completes; cumulative frames "<<frames<<"\n";
 // Pausing a job while a STATUS is in transit must not allow the old
 // authenticated response to satisfy a new job on the SAME association.
 {OtaSecureFrame gs(gw,node,101,102,root,individual,true),ns(node,gw,102,101,individual,root,false);OtaMessage q,old_status;Bytes delayed;
  {PackedSendRuntime first;assert(first.arm_bundle(gs,bundle,crypto,old.size(),base_hash));for(unsigned i=0;i<4;++i){auto *f=first.prepare();assert(f&&ns.receive(*f,q)&&first.complete(true));}
   assert(q.op==OtaOp::Poll&&first.waiting());old_status.op=OtaOp::Status;old_status.id=q.id;old_status.request=q.request;old_status.status=OtaStatus::Active;assert(ns.send(old_status,delayed));}
  PackedSendRuntime resumed;assert(resumed.arm_bundle(gs,bundle,crypto,old.size(),base_hash));for(unsigned i=0;i<4;++i){auto *f=resumed.prepare();assert(f&&ns.receive(*f,q)&&resumed.complete(true));}
  assert(q.request>old_status.request&&resumed.waiting()&&!resumed.receive(delayed)&&resumed.waiting());
  old_status.request=q.request;Bytes fresh;assert(ns.send(old_status,fresh)&&resumed.receive(fresh)&&!resumed.waiting());}
 std::cout<<"PASS: delayed authenticated STATUS from previous job rejected on same association; unique query IDs retained across pause\n";
 // A malformed partial record or conflicting duplicate cannot write a sector.
 auto receiver=std::make_unique<PackedReceiveEndpoint>();Store empty(image.size());PackedSendEndpoint sender;assert(sender.begin(manifest.data(),manifest.size(),crypto,delta));OtaMessage msg,reply;
 for(int i=0;i<3;++i){assert(sender.next(msg)&&sender.transmitted());receiver->handle(msg,policy,crypto,empty,base,dec,reply);}
 assert(sender.next(msg)&&sender.transmitted()&&receiver->handle(msg,policy,crypto,empty,base,dec,reply)&&sender.accept(reply));
 // Use a full RAW 4096-byte declaration, independent of the actual package.
 msg.op=OtaOp::RecordPart;msg.index=0;msg.data.assign(131,0);msg.data[1]=16;msg.data[2]=0;
 receiver->handle(msg,policy,crypto,empty,base,dec,reply);msg.data.back()=1;receiver->handle(msg,policy,crypto,empty,base,dec,reply);msg.op=OtaOp::Poll;msg.request=77;msg.data.clear();assert(receiver->handle(msg,policy,crypto,empty,base,dec,reply)&&reply.status==OtaStatus::Rejected&&empty.writes==0);
 std::cout<<"PASS: conflicting duplicate blocks staging before durable sector write\n";
 // Candidate FAST ledger: no automatic policy activation, no dual accounting.
 OtaAirtime budget;assert(budget.restore_eu(0,36000,360000,true));Phy low=phy;low.khz=868300;
 assert(!budget.reserve(1,low,186,true,AirtimeMode::Fast,false)&&!budget.reserve(1,phy,186,true,AirtimeMode::Fast,true));
 const auto cost=phy_airtime_ms(186,phy);unsigned count=0;while(budget.reserve(1,phy,186,true,AirtimeMode::Fast,false))++count;assert(count==288000/cost);assert(budget.reserve(1,phy,64,false,AirtimeMode::Normal,true));
 OtaAirtime reboot;assert(reboot.restore_eu(0,36000,360000)&&!reboot.reserve(1,phy,186,true,AirtimeMode::Fast,false)&&reboot.reserve(3604001,phy,186,true,AirtimeMode::Fast,false));
 std::cout<<"PASS: FAST reference ceiling, ordinary precedence and persisted debt, "<<count<<" full record frames admitted\n";
}
