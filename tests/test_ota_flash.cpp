#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_flash_esp32.h"
#include "../components/lora_api_wire/ota_running_image.h"
#include "../components/lora_api_wire/ota_boot_esp32.h"
#include "../components/lora_api_wire/ota_staging_runtime.h"
using namespace esphome::lora_api_wire;
#include <cstring>
using R=TransferResult;
static constexpr size_t CAP=16384;
static const esp_partition_t a{0x10000,CAP,0,16,true},b{0x14000,CAP,0,17,true},c{0x18000,CAP,0,18,true},bad{0x11000,CAP,0,17,true};
static const esp_partition_t *running=&a,*boot=&a,*next=&b;
static std::array<uint8_t,CAP> flash{}, active_flash{};
static std::vector<uint8_t> record,staged;
static unsigned erases=0,writes=0;
static bool erase_fail=false,write_fail=false,read_fail=false,read_corrupt=false,commit_fail=false,commit_ambiguous=false,nvs_fail=false;
const esp_partition_t *esp_ota_get_running_partition(){return running;}
const esp_partition_t *esp_ota_get_boot_partition(){return boot;}
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t*){return next;}
int esp_partition_erase_range(const esp_partition_t*p,size_t off,size_t n){assert(p==&b&&p!=running&&p!=boot&&off%4096==0&&n==4096&&off+n<=CAP);++erases;std::fill_n(flash.begin()+off,n,0xff);return erase_fail?ESP_FAIL:ESP_OK;}
int esp_partition_write(const esp_partition_t*p,size_t off,const void* ptr,size_t n){assert(p==&b&&p!=running&&p!=boot&&off%16==0&&n%16==0&&off+n<=CAP);++writes;const auto *v=static_cast<const uint8_t*>(ptr);for(size_t i=0;i<(write_fail?n/2:n);++i){assert((flash[off+i]&v[i])==v[i]);flash[off+i]=v[i];}return write_fail?ESP_FAIL:ESP_OK;}
int esp_partition_read(const esp_partition_t*p,size_t off,void* ptr,size_t n){assert((p==&a||p==&b)&&off+n<=CAP);if(read_fail)return ESP_FAIL;std::memcpy(ptr,(p==&a?active_flash:flash).data()+off,n);if(read_corrupt&&n)static_cast<uint8_t*>(ptr)[0]^=1;return ESP_OK;}
int nvs_open(const char*,int,nvs_handle_t*h){*h=1;return nvs_fail?ESP_FAIL:ESP_OK;}
void nvs_close(nvs_handle_t){staged.clear();}
int nvs_get_blob(nvs_handle_t,const char*,void*p,size_t*n){if(record.empty())return ESP_ERR_NVS_NOT_FOUND;if(*n<record.size())return ESP_FAIL;*n=record.size();std::memcpy(p,record.data(),*n);return ESP_OK;}
int nvs_set_blob(nvs_handle_t,const char*,const void*p,size_t n){const auto *q=static_cast<const uint8_t*>(p);staged.assign(q,q+n);return ESP_OK;}
int nvs_commit(nvs_handle_t){if(!commit_fail||commit_ambiguous)record=staged;return commit_fail?ESP_FAIL:ESP_OK;}
void mbedtls_gcm_init(mbedtls_gcm_context *c){*c={};}void mbedtls_gcm_free(mbedtls_gcm_context*){}
int mbedtls_gcm_setkey(mbedtls_gcm_context *c,int,const uint8_t *k,unsigned bits){if(bits!=256)return -1;std::copy_n(k,32,c->key.begin());return 0;}
int mbedtls_gcm_crypt_and_tag(mbedtls_gcm_context *c,int,size_t len,const uint8_t *nonce,size_t nl,const uint8_t *aad,size_t al,const uint8_t *in,uint8_t *out,size_t tl,uint8_t *tag){
 auto *ctx=EVP_CIPHER_CTX_new();int n=0,m=0;bool ok=ctx&&EVP_EncryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,nullptr,nullptr)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_IVLEN,int(nl),nullptr)&&EVP_EncryptInit_ex(ctx,nullptr,nullptr,c->key.data(),nonce)&&EVP_EncryptUpdate(ctx,nullptr,&n,aad,int(al))&&EVP_EncryptUpdate(ctx,out,&n,in,int(len))&&EVP_EncryptFinal_ex(ctx,out+n,&m)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_GET_TAG,int(tl),tag);EVP_CIPHER_CTX_free(ctx);return ok?0:-1;
}
int mbedtls_gcm_auth_decrypt(mbedtls_gcm_context *c,size_t len,const uint8_t *nonce,size_t nl,const uint8_t *aad,size_t al,const uint8_t *tag,size_t tl,const uint8_t *in,uint8_t *out){
 auto *ctx=EVP_CIPHER_CTX_new();int n=0,m=0;bool ok=ctx&&EVP_DecryptInit_ex(ctx,EVP_aes_256_gcm(),nullptr,nullptr,nullptr)&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_IVLEN,int(nl),nullptr)&&EVP_DecryptInit_ex(ctx,nullptr,nullptr,c->key.data(),nonce)&&EVP_DecryptUpdate(ctx,nullptr,&n,aad,int(al))&&EVP_DecryptUpdate(ctx,out,&n,in,int(len))&&EVP_CIPHER_CTX_ctrl(ctx,EVP_CTRL_GCM_SET_TAG,int(tl),const_cast<uint8_t*>(tag))&&EVP_DecryptFinal_ex(ctx,out+n,&m)>0;EVP_CIPHER_CTX_free(ctx);return ok?0:-1;
}
int main(int argc,char **argv){assert(argc==4);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);assert(image.size()==8192+37);
 OpenSslCrypto crypto;Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,0,true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
 auto begin=[&](Esp32OtaStorage&s,TransferReceiver&r){assert(s.open());policy.inactive_capacity=s.capacity();return r.begin(manifest.data(),manifest.size(),policy,crypto,s);};
 auto block=[&](Esp32OtaStorage&s,TransferReceiver&r,uint32_t off){R result=R::NotActive;const uint32_t end=std::min<uint32_t>(off+4096,image.size());for(;off<end;off+=128)result=r.receive(off/128,image.data()+off,std::min<uint32_t>(128,end-off),s);return result;};
 {Esp32OtaStorage s;next=&a;assert(!s.open());next=&bad;assert(!s.open());next=&b;boot=&b;assert(!s.open());boot=&a;assert(s.open());assert(s.capacity()==CAP);assert(!s.write_block(0,image.data(),128));assert(erases==0);}
 {Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok);assert(block(s,r,0)==R::BlockCommitted);assert(r.progress().committed==4096);assert(record.size()==68);assert(erases==1);}
 auto original=record;
 for(int fault=0;fault<4;++fault){Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok&&r.progress().committed==4096);erase_fail=fault==0;write_fail=fault==1;read_corrupt=fault==2;commit_fail=fault==3;assert(block(s,r,4096)==R::StorageError);assert(record==original);assert(!r.active());assert(std::equal(image.begin(),image.begin()+4096,flash.begin()));erase_fail=write_fail=read_corrupt=commit_fail=false;}
 {Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok);commit_fail=commit_ambiguous=true;assert(block(s,r,4096)==R::StorageError);commit_fail=commit_ambiguous=false;}
 {Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok&&r.progress().committed==8192);assert(block(s,r,8192)==R::BlockCommitted);assert(r.finish(s)==R::Verified);assert(std::equal(image.begin(),image.end(),flash.begin()));assert(std::all_of(flash.begin()+image.size(),flash.begin()+8240,[](auto x){return x==0xff;}));assert(r.receive(0,image.data(),128,s)==R::Duplicate);}
 std::cout<<"PASS: inactive flash staging; erase/write/readback/checkpoint faults; ambiguous commit; encrypted short-tail padding; complete SHA-256\n";
 {Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok&&r.progress().committed==image.size());read_fail=true;assert(r.finish(s)==R::StorageError);read_fail=false;}
 {Esp32OtaStorage s;TransferReceiver r;assert(begin(s,r)==R::Ok);flash[1]^=1;assert(r.finish(s)==R::HashMismatch);flash[1]^=1;}
 {Esp32OtaStorage s;assert(s.open());Checkpoint ck{};assert(s.load(ck)==LoadCheckpoint::Present);boot=&b;assert(!s.read(0,ck.data(),1));boot=&a;next=&c;assert(!s.save(ck));next=&b;}
 {Esp32OtaStorage s;next=&c;assert(s.open());Checkpoint ck{};assert(s.load(ck)==LoadCheckpoint::Error);next=&b;}
 {Esp32OtaStorage s;assert(s.open());Checkpoint ck{};record[8]^=1;assert(s.load(ck)==LoadCheckpoint::Error);record[8]^=1;nvs_fail=true;assert(s.load(ck)==LoadCheckpoint::Error);nvs_fail=false;}
 std::cout<<"PASS: boot/running guard, slot binding, corrupt NVS, failed hash and changed flash rejected\n";
 // Signed manifest via actual authenticated frames and the staging dispatcher.
 record.clear();Esp32OtaStorage s;OtaOwnership owner;OtaStagingRuntime<Esp32OtaStorage,OpenSslCrypto> runtime(s,crypto,owner);
 Key down{},up{};down.fill(0x31);up.fill(0x92);Mac gw{2,0,0,0,0,2},node=policy.target;
 OtaSecureFrame tx(gw,node,1,1,down,up,true),rx(node,gw,1,1,up,down,false);
 OtaSendEndpoint sender;assert(sender.begin(manifest.data(),manifest.size(),crypto));
 auto source=[&](uint32_t off,uint8_t*p,size_t n){std::copy_n(image.data()+off,n,p);return true;};
 OtaMessage m,reply;Bytes pkt,resp;assert(sender.next(source,m)&&tx.send(m,pkt));
 assert(runtime.receive(pkt,resp)==StageRx::Ignored&&resp.empty());
 assert(!runtime.arm(tx,policy));auto wrong=policy;wrong.target=gw;assert(!runtime.arm(rx,wrong));
 {auto external=owner.acquire(OtaOwnership::Kind::OtherOta);assert(external&&!runtime.arm(rx,policy));}
 assert(runtime.arm(rx,policy)&&!runtime.arm(rx,policy)&&!owner.acquire(OtaOwnership::Kind::Boot));
 unsigned frames=0;while(!sender.done()&&!sender.failed()&&frames<200){assert(sender.next(source,m)&&tx.send(m,pkt)&&sender.transmitted());++frames;
  auto corrupt=pkt;corrupt.back()^=1;assert(runtime.receive(corrupt,resp)==StageRx::Ignored);
  const auto status=runtime.receive(pkt,resp);assert(status==StageRx::Consumed||status==StageRx::Response);
  if(status==StageRx::Response)assert(tx.receive(resp,reply)&&sender.accept(reply));
  assert(runtime.receive(pkt,resp)==StageRx::Ignored&&resp.empty());}
 assert(sender.done());assert(std::equal(image.begin(),image.end(),flash.begin()));runtime.disarm();assert(runtime.receive(pkt,resp)==StageRx::Ignored);assert(owner.current()==OtaOwnership::Kind::None);
 {Esp32RunningImage base;std::copy(image.begin(),image.end(),active_flash.begin());Digest observed{},expected{};assert(!base.open(CAP+1)&&base.open(image.size())&&crypto.sha256(image.data(),image.size(),expected)&&base.hash_image(image.size(),observed)&&observed==expected);assert(!base.hash_image(image.size()-1,observed));auto installed=policy;installed.installed_release=42;assert(base.identify(manifest.data(),manifest.size(),installed,crypto,observed)&&observed==expected);installed.installed_release=43;assert(!base.identify(manifest.data(),manifest.size(),installed,crypto,observed)&&!base.image_size());installed.installed_release=42;active_flash[1]^=1;assert(!base.identify(manifest.data(),manifest.size(),installed,crypto,observed)&&!base.image_size());active_flash[1]^=1;assert(base.identify(manifest.data(),manifest.size(),installed,crypto,observed));read_fail=true;assert(!base.hash_image(image.size(),observed));read_fail=false;running=&b;assert(!base.image_size()&&!base.read(0,observed.data(),1));running=&a;}
 std::cout<<"PASS: running partition exact identity, read failure and partition change; exclusive raw staging ownership\n";
 std::cout<<"PASS: signed and AES-GCM authenticated OTA staging dispatcher, explicit arm/disarm, wrong target, tamper and replay rejected; "<<frames<<" application messages\n";
}
