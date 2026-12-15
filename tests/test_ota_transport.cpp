#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_boot_health.h"
#include "../components/lora_api_wire/ota_airtime.h"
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
  LoadCheckpoint load(Checkpoint &out){if(load_error)return LoadCheckpoint::Error;if(!present)return LoadCheckpoint::Missing;out=cp;return LoadCheckpoint::Present;}
  bool save(const Checkpoint &c){++saves;if(save_error)return false;cp=c;present=true;return !save_then_error;}
  bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&n<=BLOCK_SIZE&&off+n<=data.size());++writes;if(write_error){std::copy_n(p,n/2,data.begin()+off);return false;}std::copy_n(p,n,data.begin()+off);return true;}
  bool read(uint32_t off,uint8_t *p,size_t n){if(read_error)return false;assert(off+n<=data.size());std::copy_n(data.data()+off,n,p);return true;}
  bool hash_image(uint32_t n,Digest &d){if(hash_error)return false;assert(n<=data.size());return OpenSslCrypto{}.sha256(data.data(),n,d);}
};
static void test_boot_health(const Manifest &m){
 Key down{},up{};down.fill(31);up.fill(92);Mac gateway{2,0,0,0,0,2};
 auto ns=std::make_shared<OtaSecureFrame>(m.target,gateway,7,9,up,down,false);
 OtaSecureFrame gs(gateway,m.target,9,7,down,up,true);
 auto id=BootHealthIdentity::from(m);BootHealthClient client;
 const uint32_t start=UINT32_MAX-100;
 assert(!client.begin(ns,id,0,start));assert(client.begin(ns,id,12345,start));
 OtaMessage q,r,decoded;Bytes req,reply,plain;
 assert(client.prepare(start,req));assert(gs.receive(req,q)&&q.op==OtaOp::BootChallenge);
 assert(!gs.receive(req,decoded));assert(!gs.send(q,reply));
 assert(!boot_health_response(q,id,false,r));auto wrong=id;wrong.digest.back()^=1;assert(!boot_health_response(q,wrong,true,r));
 assert(boot_health_response(q,id,true,r)&&!ns->send(r,reply));
 assert(!client.accept(*ns,r,start));client.queued();auto wrong_query=r;++wrong_query.request;assert(!client.accept(*ns,wrong_query,start));
 assert(make_boot_health(OtaOp::BootResponse,id,54321,r.request,decoded)&&!client.accept(*ns,decoded,start));
 assert(gs.send(r,reply));auto bad=reply;bad.back()^=1;assert(!ns->receive(bad,decoded));assert(ns->receive(reply,decoded));assert(!ns->receive(reply,q));
 OtaSecureFrame other(m.target,gateway,8,9,up,down,false);assert(!client.accept(other,decoded,start));
 assert(client.accept(*ns,decoded,start));auto proof=client.proof(start);assert(proof.challenge==12345&&proof.association==client.association());
 assert(client.proof(start+BootHealthClient::FRESH_MS-1).challenge==12345&&!client.proof(start+BootHealthClient::FRESH_MS).challenge);
 assert(!client.accept(*ns,decoded,start+BootHealthClient::DEADLINE_MS));
 assert(encode_message(r,plain));for(size_t n=0;n<plain.size();++n){Bytes truncated(plain.begin(),plain.begin()+n);assert(!decode_message(truncated,q));}
 auto bad_id=r;bad_id.id[0]^=1;uint64_t c;assert(!parse_boot_health(bad_id,wrong,c));
 client.reset();assert(!client.proof(start).challenge);
 std::cout<<"PASS: boot health codec, AEAD roles, full identity, challenge correlation, wrong session, replay/tamper and wrap-safe expiry\n";
}
int main(int argc,char **argv){
 assert(argc==4);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);OpenSslCrypto crypto;
 Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
 Manifest decoded_manifest{};assert(decode(manifest.data(),manifest.size(),decoded_manifest));test_boot_health(decoded_manifest);
 Key down{},up{};down.fill(0x31);up.fill(0x92);Mac gw{2,0,0,0,0,2},node=policy.target;
 Store storage(image.size());std::mt19937 rng(803);unsigned dropped=0,duplicates=0,frames=0;
 auto run=[&](uint32_t epoch,bool interrupt){
  OtaSecureFrame a(gw,node,epoch,epoch,down,up,true),b(node,gw,epoch,epoch,up,down,false);
  OtaSendEndpoint sender;OtaReceiveEndpoint receiver;assert(sender.begin(manifest.data(),manifest.size(),crypto));
  auto source=[&](uint32_t off,uint8_t *p,size_t n){assert(off+n<=image.size());std::copy_n(image.data()+off,n,p);return true;};
  for(size_t steps=0;steps<8*(image.size()/CHUNK_SIZE+1)+2000&&!sender.done()&&!sender.failed();++steps){
   OtaMessage msg,decoded,reply;Bytes packet,resp;
   assert(sender.next(source,msg));
   // Repeated scheduling attempts before actual TX must be byte-identical.
   OtaMessage again;Bytes x,y;assert(sender.next(source,again)&&encode_message(msg,x)&&encode_message(again,y)&&x==y);
   assert(a.send(msg,packet)&&sender.transmitted());++frames;assert(packet.size()<=194);
   // Actual authenticated frames with deterministic loss; replay and tamper.
   auto bad=packet;bad.back()^=1;assert(!b.receive(bad,decoded));
   if(rng()%5==0){++dropped;if(msg.op==OtaOp::Poll||msg.op==OtaOp::Finish)sender.timeout();continue;}
   assert(b.receive(packet,decoded));assert(!b.receive(packet,decoded));++duplicates;
   if(receiver.handle(decoded,policy,crypto,storage,reply)){
    assert(b.send(reply,resp));++frames;
    if(rng()%5==0){++dropped;sender.timeout();continue;}
    assert(a.receive(resp,decoded));assert(!a.receive(resp,decoded));++duplicates;assert(sender.accept(decoded));
   }else if(msg.op==OtaOp::Poll||msg.op==OtaOp::Finish)sender.timeout();
   if(interrupt&&sender.committed()>=BLOCK_SIZE){assert(!sender.done());return;}
  }
  assert(!interrupt&&sender.done()&&!sender.failed()&&sender.committed()==image.size()&&storage.data==image);
 };
 run(1,true);assert(storage.writes==1);run(2,false);assert(storage.writes==(image.size()+BLOCK_SIZE-1)/BLOCK_SIZE);
 std::cout<<"PASS: encrypted selective transfer, restart after durable block, "<<image.size()<<" image bytes, "<<frames<<" frames, "<<dropped<<" dropped, "<<duplicates<<" replays rejected; final image identical\n";
 // Strict codec / direction / peer and epoch checks, randomized malformed input.
 OtaMessage m;Digest d{};assert(crypto.sha256(manifest.data(),BODY_SIZE,d));m.id=short_id(d);m.op=OtaOp::Chunk;m.data.resize(128);Bytes p;assert(encode_message(m,p)&&p.size()==149);
 OtaMessage out;for(size_t n=0;n<21;++n)assert(!decode_message(Bytes(p.begin(),p.begin()+n),out));
 for(unsigned i=0;i<10000;++i){Bytes fuzz(rng()%200);for(auto &v:fuzz)v=uint8_t(rng());if(decode_message(fuzz,out)){Bytes canonical;assert(encode_message(out,canonical)&&canonical==fuzz);}}
 OtaSecureFrame a(gw,node,3,3,down,up,true),b(node,gw,3,3,up,down,false),wrong(node,gw,4,4,up,down,false);assert(a.send(m,p));assert(!wrong.receive(p,out));assert(!a.receive(p,out));assert(b.receive(p,out));
 std::cout<<"PASS: strict codec, 10000 random inputs, direction, epoch, authentication and frame limits\n";
 // Budget ledger shares all traffic across modes; no debt reset on mode switch.
 OtaAirtime cold;assert(cold.restore_eu(0,36000,360000));Phy cold_phy{};
 assert(!cold.reserve(1,cold_phy,183,false,AirtimeMode::Normal,false));
 assert(cold.reserve(3604000,cold_phy,183,false,AirtimeMode::Normal,false));
 durable.clear(); // independent explicitly idle test fixture, not a production reset
 OtaAirtime budget;assert(budget.restore_eu(0,36000,360000,true));Phy low{},high{};high.khz=869525;
 assert(!budget.reserve(1,low,183,true,AirtimeMode::Fast,false));assert(!budget.override_lab(true,1));
 assert(!budget.reserve(1,low,183,true,AirtimeMode::Normal,true));
 const auto cost=phy_airtime_ms(183,low);unsigned count=0;while(budget.reserve(1,low,183,true,AirtimeMode::Normal,false))++count;assert(count==28800/cost);
 assert(budget.reserve(1,low,183,false,AirtimeMode::Normal,true));assert(budget.reserve(1,high,183,true,AirtimeMode::Fast,false));
 unsigned hc=1;while(budget.reserve(1,high,183,true,AirtimeMode::Fast,false))++hc;assert(hc==288000/cost);
 assert(!budget.reserve(1,high,183,true,AirtimeMode::Normal,false));assert(budget.reserve(1,high,183,false,AirtimeMode::Normal,true));
 OtaAirtime resumed;assert(resumed.restore_eu(0,36000,360000));assert(!resumed.reserve(1,high,183,true,AirtimeMode::Fast,false));
 assert(resumed.reserve(3604001,high,183,true,AirtimeMode::Fast,false));
 fail_commit=true;OtaAirtime fault;assert(fault.restore_eu(0,36000,360000));assert(!fault.reserve(3604001,low,183,true,AirtimeMode::Normal,false));fail_commit=false;
 OtaAirtime lab;assert(lab.restore_lab(0,36000,true,true)&&lab.override_lab(true,0));assert(lab.reserve(1,low,183,true,AirtimeMode::Laboratory,false));assert(!lab.reserve(1800000,low,183,true,AirtimeMode::Laboratory,false));
 std::cout<<"PASS: durable separate EU ledgers, OTA reserve, queue precedence, reboot debt, NVS failure and lab expiry; low="<<count<<", high="<<hc<<" frames\n";
}
