#include "../../components/lora_api_wire/delta.h"
// Exercise the real gateway and node C++ implementations with fake hardware,
// deterministic clock/packet loss, simulated NVS, and real AES-GCM/HMAC via OpenSSL.
// This does NOT validate the ESP-IDF or ESPHome SX126x driver or actual RF timing.
#include "../../components/lora_api_gateway/lora_api_gateway.h"
#include "../../components/lora_api_node/lora_api_node.h"
#include "../../components/lora_radio/lora_radio.h"
#include "../../components/lora_gateway_survey/lora_gateway_survey.h"
#include "nvs.h"
#include "esp_mac.h"
#include "esphome/core/hal.h"
#include "esphome/core/application.h"
#include "../../components/lora_api_node/entity_catalog.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <cassert>
#include <deque>
#include <map>
#include <iostream>
#include <cstdarg>
#include <cstdio>
using namespace esphome;
using namespace esphome::lora_api_wire;
namespace p=lora_api_gateway::protocol;
static uint32_t clock_ms=0;
static Mac fake_mac{1,2,3,4,5,6};
static Mac gateway_mac{7,8,9,10,11,12};
static std::map<std::string,uint32_t> nvs_values;
static std::map<unsigned,std::string> nvs_handles;
static std::map<std::string,Bytes> nvs_blobs;
static bool fail_nvs_writes=false;
static std::string device_namespace;
static unsigned settings_writes=0,handle_seq=0;
static unsigned descriptor_count=0,command_tx=0,drop_receipts=0;
static bool drop_all_receipts=false;
static bool drop_extended_part_once=false;
static unsigned delta_frames=0,compact_frames=0,drop_delta_ack=0;
static uint32_t delta_sequence=0;
static uint32_t drop_snapshot_frequency=0,drop_ack_frequency=0,expect_gateway_frequency=0;
static Operation last_op=Operation::None;static bool lose_commit_receipt=false;
static Operation drop_multi_op=Operation::None;static int drop_multi_slot=-1;static bool drop_multi_receipt=false;
static std::array<Operation,8> multi_last_op{};
static Bytes last_command,first_full_snapshot,old_offer,old_confirm,old_request,associated_snapshot;
static Bytes last_restart;static unsigned restart_count=0;
static unsigned join_requests=0,join_offers=0,join_confirms=0,drop_join_confirm=0,drop_join_offer=0;
static Phy radio_phy(const sx126x::SX126x &r){return {r.frequency/1000u,LORA_BW_KHZ[unsigned(r.bw)],r.sf,uint8_t(r.cr+4),uint8_t(r.preamble)};}
struct Frame {sx126x::SX126x *source;Bytes packet;uint32_t due;uint32_t frequency;Phy phy;};
static std::deque<Frame> air;
uint32_t esphome::millis(){return clock_ms;}
static int64_t clock_us_extra=0;
int64_t esp_timer_get_time(){return int64_t(clock_ms)*1000+(++clock_us_extra);}
void esphome::delay(uint32_t t){clock_ms+=t;}void esphome::delayMicroseconds(uint32_t t){clock_us_extra+=t;}
static bool busy_gpio=false,dio_gpio=false;
int gpio_get_level(int pin){return pin==13?busy_gpio:dio_gpio;}

static std::vector<std::string> bench_log;
void mock_log(const char*,const char* fmt,...){if(std::strncmp(fmt,"RF_BENCH_",9)!=0)return;char buf[512];va_list ap;va_start(ap,fmt);std::vsnprintf(buf,sizeof(buf),fmt,ap);va_end(ap);bench_log.emplace_back(buf);}
bool sensor::Sensor::has_state(){return valid;}
int esp_read_mac(uint8_t *p,int){std::copy(fake_mac.begin(),fake_mac.end(),p);return ESP_OK;}
int nvs_open(const char *ns,int,nvs_handle_t *h){*h=++handle_seq;nvs_handles[*h]=device_namespace+ns;return ESP_OK;}
int nvs_get_u32(nvs_handle_t h,const char *k,uint32_t *v){auto it=nvs_values.find(nvs_handles.at(h)+"/"+k);if(it==nvs_values.end())return ESP_ERR_NVS_NOT_FOUND;*v=it->second;return ESP_OK;}
int nvs_set_u32(nvs_handle_t h,const char *k,uint32_t v){if(fail_nvs_writes)return ESP_FAIL;auto ns=nvs_handles.at(h)+"/"+k;nvs_values[ns]=v;if(ns=="lap_node_cfg/settings")++settings_writes;return ESP_OK;}
int nvs_commit(nvs_handle_t){return ESP_OK;}void nvs_close(nvs_handle_t h){nvs_handles.erase(h);}
int nvs_get_blob(nvs_handle_t h,const char *k,void *v,size_t *len){auto it=nvs_blobs.find(nvs_handles.at(h)+"/"+k);if(it==nvs_blobs.end())return ESP_ERR_NVS_NOT_FOUND;if(*len<it->second.size())return ESP_FAIL;*len=it->second.size();std::memcpy(v,it->second.data(),*len);return ESP_OK;}
int nvs_set_blob(nvs_handle_t h,const char *k,const void *v,size_t len){if(fail_nvs_writes)return ESP_FAIL;auto p=static_cast<const uint8_t*>(v);nvs_blobs[nvs_handles.at(h)+"/"+k]=Bytes(p,p+len);return ESP_OK;}
#if LAP_NATIVE_ASYNC
sx126x::SX126xError sx126x::SX126x::start_transmit_async(SX126xTransmitListener *l,const uint8_t *data,size_t size,uint32_t){if(listener||receiving||reject_once){reject_once=false;return SX126xError::SX126X_ERROR_BUSY;}listener=l;air.push_back({this,Bytes(data,data+size),clock_ms+phy_airtime_ms(size,radio_phy(*this)),frequency,radio_phy(*this)});return SX126xError::SX126X_ERROR_NONE;}
#else
sx126x::SX126xError sx126x::SX126x::transmit_packet(const uint8_t *data,size_t size){air.push_back({this,Bytes(data,data+size),clock_ms+phy_airtime_ms(size,radio_phy(*this)),frequency,radio_phy(*this)});return sx126x::SX126xError::NONE;}
#endif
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
// LAN Noise and mDNS are intentionally not exercised by this simulator.
int noise_cipherstate_encrypt(NoiseCipherState*,NoiseBuffer*){return -1;}int noise_cipherstate_decrypt(NoiseCipherState*,NoiseBuffer*){return -1;}int noise_cipherstate_free(NoiseCipherState*){return 0;}
void noise::NoiseContext::set_psk(const uint8_t*){}
int noise::NoiseResponderHandshake::init(noise::NoiseContext&,const uint8_t*,size_t){return -1;}
int noise::NoiseResponderHandshake::read_message(const uint8_t*,size_t){return -1;}
noise::NoiseResponderHandshake::Action noise::NoiseResponderHandshake::action(){return Action::ACTION_WRITE;}
int noise::NoiseResponderHandshake::write_message(uint8_t*,size_t,size_t&){return -1;}int noise::NoiseResponderHandshake::split(NoiseCipherState*&,NoiseCipherState*&){return -1;}
void lora_api_gateway::LoraApiGateway::update_mdns(uint32_t){}
class Gateway : public lora_api_gateway::LoraApiGateway {
 public:
  void init(sx126x::SX126x *r,const Key &k,uint32_t epoch){set_radio(r);assert(restore_peers()&&budget_.restore("lap_gw_air",clock_ms));radio_key_=k;gateway_mac_=gateway_mac;gateway_epoch_=epoch;assert(control_key(k,gateway_mac_,true,down_key_));control_ready_=true;restore_channel_preference();nodes_[0].timeout_ms=420000;p::init_controls(nodes_[0]);}
  bool ensure_listener(unsigned) override{return true;}
  p::Node &state(unsigned i=0){return nodes_[i];}
  const Association &session_at(unsigned i)const{return peers_[i].association;}
  int slot(const Mac &m)const{return find_peer(m);}
  void power_at(unsigned i,int v){p::Bytes b;p::fixed_field(b,1,state(i).power.key);p::float_field(b,2,v);queue_command({51,b},i);}
  const Association &session()const{return peers_[0].association;}
  void clear_baseline(){peers_[0].descriptor={};}
  void power(int v){p::Bytes b;p::fixed_field(b,1,state().power.key);p::float_field(b,2,v);queue_command({51,b});}
  void interval(int v){p::Bytes b;p::fixed_field(b,1,state().interval.key);p::float_field(b,2,v);queue_command({51,b});}
  void ping(){p::Bytes b;p::fixed_field(b,1,p::entity_key("proxy_ping"));queue_command({62,b});}
  void snapshot(){p::Bytes b;p::fixed_field(b,1,p::entity_key("proxy_request_snapshot"));queue_command({62,b});}
  void lab_command(bool enabled){p::Bytes b;p::fixed_field(b,1,p::entity_key(enabled?"proxy_lab_enable":"proxy_lab_disable"));queue_command({62,b});}
  void announce_restart(){arm_restart_announcements();}
  void deny_airtime(){budget_.limit_ms=0;}
  uint32_t radio_tx_count()const{return tx_started_;}
};
class Node : public lora_api_node::LoraApiNode {
 public:
  void init(sx126x::SX126x *r,const Key &k,sensor::Sensor *sensor,bool discover=false,const std::string &network="home",const std::string &name="tracker",bool lab=false){set_discovery(discover,network);set_radio(r);set_policy(14,36000,10,22,lab?2:0);set_lab_override_allowed(lab);set_identity(name,name);for(unsigned i=0;i<k.size();i++)set_key_byte(i,k[i]);add_sensor(sensor,"battery","Battery","V","voltage",2);setup();}
  bool prepare(){return prepare_catalog();}
  const Snapshot &catalog()const{return snapshot_;}
  void init_auto(sx126x::SX126x *r,const Key &k){set_auto_discovery(true);set_nmea_fix_guard(false);set_discovery(true,"home");set_radio(r);set_policy(14,36000,10,22,0);for(unsigned i=0;i<k.size();i++)set_key_byte(i,k[i]);setup();}
  bool override_active(){return budget_.override_active(clock_ms);}
  bool associated()const{return join_state_==JoinState::Associated&&join_verified_;}
  void force_snapshot(){next_snapshot_=clock_ms;}
  void force_descriptor(){force_full_=true;next_snapshot_=clock_ms;}
  void limit_telemetry_remaining(uint32_t extra){budget_.expire(clock_ms);budget_.limit_ms=(budget_.used+extra)*10/9;}
  int power()const{return power_;}
  unsigned interval()const{return interval_;}
  uint32_t sequence()const{return seq_;}
  uint32_t periodic_due()const{return next_snapshot_;}
  void deny_airtime(){budget_.limit_ms=0;}
};
static void step(Gateway &g,Node &n,sx126x::SX126x &gr,sx126x::SX126x &nr,uint32_t duration,const Key &key){
 for(uint32_t end=clock_ms+duration;clock_ms<end;clock_ms+=10){
  g.loop();n.loop();
  if(expect_gateway_frequency)assert(gr.frequency==expect_gateway_frequency);
  // Deliver only complete packets. The fake clock includes airtime, but does not model chip setup latency or actual interference.
  for(auto it=air.begin();it!=air.end();){if(it->due>clock_ms){++it;continue;}auto f=std::move(*it);it=air.erase(it);Header h;assert(parse_header(f.packet,h));
#if LAP_NATIVE_ASYNC
   auto *listener=f.source->listener;assert(listener);f.source->listener=nullptr;
   if(f.source->fail_once){f.source->fail_once=false;listener->on_transmit_complete(sx126x::SX126xError::SX126X_ERROR_TIMEOUT);continue;}
   listener->on_transmit_complete(sx126x::SX126xError::SX126X_ERROR_NONE);
   // Half-duplex radio cannot deliver while the destination is transmitting.
   auto *destination=f.source==&gr?&nr:&gr;if(destination->is_transmitting())continue;
#endif
   if(f.phy!=radio_phy(f.source==&gr?nr:gr))continue;
   if(f.source==&gr){Key k;Bytes b;Control c;
    if(h.version==DISCOVERY_VERSION){Key dk;Bytes raw;JoinMessage j;assert(discovery_key(key,h.mac,true,dk));
     if(unseal(dk,f.packet,h,raw)&&decode_join(raw,j)&&j.kind==JoinKind::Restart){last_restart=f.packet;++restart_count;n.receive_packet(f.packet,-93,9);continue;}
     ++join_offers;if(old_offer.empty())old_offer=f.packet;if(drop_join_offer){--drop_join_offer;continue;}n.receive_packet(f.packet,-93,9);continue;}
    if(g.session().valid)k=g.session().down;else assert(control_key(key,h.mac,true,k));
    assert(unseal(k,f.packet,h,b)&&decode_control(b,c));if(c.sequence==0){++command_tx;last_command=f.packet;last_op=c.op;if(c.op==Operation::ChannelVerify&&drop_ack_frequency==f.frequency)continue;}else if(drop_ack_frequency==f.frequency)continue;else if(drop_delta_ack&&c.sequence==delta_sequence){--drop_delta_ack;continue;}n.receive_packet(f.packet,-93,9);}
   else if(f.source==&nr){
    if(h.version==DISCOVERY_VERSION){Key k;Bytes b;JoinMessage j;assert(discovery_key(key,h.mac,false,k));
     if(unseal(k,f.packet,h,b)&&decode_join(b,j)&&j.kind==JoinKind::Request){++join_requests;if(old_request.empty())old_request=f.packet;}
     else{++join_confirms;if(old_confirm.empty())old_confirm=f.packet;if(drop_join_confirm){--drop_join_confirm;continue;}}
     g.receive_packet(f.packet,-91,10);continue;}
    if(h.version==ASSOCIATED_VERSION){if(drop_snapshot_frequency==f.frequency)continue;if(drop_extended_part_once&&h.count>4&&h.index==2){drop_extended_part_once=false;continue;}++descriptor_count;if(h.count==1&&g.session().valid){Bytes raw;Header check=h;if(unseal(g.session().data,f.packet,check,raw)){if(is_delta(raw)){++delta_frames;delta_sequence=h.seq;}else if(is_compact(raw))++compact_frames;}}if(associated_snapshot.empty())associated_snapshot=f.packet;g.receive_packet(f.packet,-91,10);continue;}
    if(h.version==1){++descriptor_count;if(first_full_snapshot.empty()&&h.count==1){Bytes raw;Header check;assert(unseal(key,f.packet,check,raw));if(!is_compact(raw))first_full_snapshot=f.packet;}}else if(h.version==CONTROL_VERSION&&((lose_commit_receipt&&last_op==Operation::ChannelCommit)||(drop_snapshot_frequency==f.frequency&&last_op==Operation::ChannelVerify))){
     Header sent;Receipt rr;Bytes rb;if(parse_header(last_command,sent)&&g.session().valid&&unseal(g.session().up,f.packet,h,rb)&&decode_receipt(rb,rr)&&rr.sequence==sent.seq)continue;
    }else if(drop_all_receipts||drop_receipts){if(drop_receipts)--drop_receipts;continue;}g.receive_packet(f.packet,-91,10);}
   else assert(false);
  }
 }
}
// Multiple physical nodes share the radio medium, not their simulated NVS.
// This models delivery/half-duplex admission, not RF collision or capture physics.
struct SimPeer {Node *node; sx126x::SX126x *radio; std::string ns; bool enabled=true;};
static void multi_step(Gateway &g,sx126x::SX126x &gr,std::vector<SimPeer> &nodes,uint32_t duration){
 for(uint32_t end=clock_ms+duration;clock_ms<end;clock_ms+=10){
  device_namespace.clear();g.loop();
  for(auto &n:nodes)if(n.enabled){device_namespace=n.ns;n.node->loop();}
  for(auto it=air.begin();it!=air.end();){
   if(it->due>clock_ms){++it;continue;}auto f=std::move(*it);it=air.erase(it);
   device_namespace.clear();for(auto &n:nodes)if(n.radio==f.source)device_namespace=n.ns;
#if LAP_NATIVE_ASYNC
   auto *listener=f.source->listener;assert(listener);f.source->listener=nullptr;listener->on_transmit_complete(sx126x::SX126xError::SX126X_ERROR_NONE);
#endif
   if(f.source==&gr){for(auto &n:nodes){if(!n.enabled||radio_phy(*n.radio)!=f.phy)continue;
#if LAP_NATIVE_ASYNC
    if(n.radio->is_transmitting())continue;
#endif
    unsigned slot=unsigned(&n-&nodes[0]);Header h;Bytes raw;Control c;
    if(parse_header(f.packet,h)&&h.version==CONTROL_VERSION&&g.session_at(slot).valid&&unseal(g.session_at(slot).down,f.packet,h,raw)&&decode_control(raw,c)&&c.sequence==0){
     multi_last_op[slot]=c.op;if(!drop_multi_receipt&&int(slot)==drop_multi_slot&&c.op==drop_multi_op)continue;
    }
    device_namespace=n.ns;n.node->receive_packet(f.packet,-91,10);}}
   else if(f.phy==radio_phy(gr)){
#if LAP_NATIVE_ASYNC
    if(gr.is_transmitting())continue;
#endif
    bool drop=false;for(unsigned slot=0;slot<nodes.size();++slot)if(nodes[slot].radio==f.source&&int(slot)==drop_multi_slot&&drop_multi_receipt&&multi_last_op[slot]==drop_multi_op){Header h;if(parse_header(f.packet,h)&&h.version==CONTROL_VERSION)drop=true;}
    if(!drop){device_namespace.clear();g.receive_packet(f.packet,-90,10);}
   }
  }
 }
 device_namespace.clear();
}
static void test_multi(const Key &key,bool scan){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 if(scan)nvs_values["lap_channel/preferred"]=868500;
 sx126x::SX126x gr,r0,r1,r2;Gateway g;g.set_scan_discovery(scan);g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n0,n1,n2;sensor::Sensor s0,s1,s2;s0.state=1;s1.state=2;s2.state=3;
 const Mac m0{1,2,3,4,5,10},m1{1,2,3,4,5,11},m2{1,2,3,4,5,12};
 std::vector<SimPeer> nodes;
 auto enroll=[&](Node &n,sx126x::SX126x &r,sensor::Sensor &s,const Mac &m,const char *name){
  fake_mac=m;device_namespace=std::string(name)+"/";n.set_scan_discovery(scan);n.init(&r,key,&s,true,"home",name);nodes.push_back({&n,&r,device_namespace});device_namespace.clear();
  multi_step(g,gr,nodes,scan?100000:12000);
 };
 enroll(n0,r0,s0,m0,"peer-a");enroll(n1,r1,s1,m1,"peer-b");enroll(n2,r2,s2,m2,"peer-c");
 assert(g.registered_nodes()==3&&g.online_nodes()==3);
 assert(g.slot(m0)==0&&g.slot(m1)==1&&g.slot(m2)==2);
 assert(g.state(0).port==6054&&g.state(1).port==6055&&g.state(2).port==6056);
 assert(g.session_at(0).down!=g.session_at(1).down&&g.session_at(1).down!=g.session_at(2).down);
 assert(g.state(0).sensors[0].value==1&&g.state(1).sensors[0].value==2&&g.state(2).sensors[0].value==3);
 g.power_at(0,8);g.power_at(1,9);g.power_at(2,12);multi_step(g,gr,nodes,6000);
 assert(n0.power()==8&&n1.power()==9&&n2.power()==12);
 assert(g.state(0).power.value==8&&g.state(1).power.value==9&&g.state(2).power.value==12);
 // All three must prepare before any retune. A rejecting member leaves the old channel intact.
 auto old=g.active_channel();n2.set_channel_mask(BOOTSTRAP_ONLY);
 assert(g.request_channel(869525));multi_step(g,gr,nodes,20000);
 assert(!g.migrating()&&g.active_channel()==old&&r0.frequency==old*1000u&&r1.frequency==old*1000u&&r2.frequency==old*1000u);
 n2.set_channel_mask(ALL_CHANNELS);
 drop_multi_slot=2;drop_multi_op=Operation::ChannelPrepare;drop_multi_receipt=true;
 assert(g.request_channel(869525));multi_step(g,gr,nodes,20000);
 assert(!g.migrating()&&g.active_channel()==old&&r0.frequency==old*1000u&&r1.frequency==old*1000u&&r2.frequency==old*1000u);
 drop_multi_slot=-1;drop_multi_op=Operation::None;drop_multi_receipt=false;
 assert(g.request_channel(869525));multi_step(g,gr,nodes,35000);
 assert(!g.migrating()&&g.preferred_channel()==869525&&g.active_channel()==869525&&r0.frequency==869525000&&r1.frequency==869525000&&r2.frequency==869525000);
 assert(g.request_channel(868200));multi_step(g,gr,nodes,35000);
 assert(!g.migrating()&&g.active_channel()==868200&&g.preferred_channel()==868200&&r0.frequency==868200000&&r1.frequency==868200000&&r2.frequency==868200000);
 // Verify failure in only one peer cannot publish a durable new channel.
 drop_multi_slot=2;drop_multi_op=Operation::ChannelVerify;drop_multi_receipt=false;
 assert(g.request_channel(868400));multi_step(g,gr,nodes,35000);
 assert(!g.migrating()&&g.preferred_channel()==868200&&g.active_channel()==868200);
 drop_multi_slot=-1;drop_multi_op=Operation::None;multi_step(g,gr,nodes,250000);
 assert(g.online_nodes()==3&&r0.frequency==868200000&&r1.frequency==868200000&&r2.frequency==868200000);
 // A lost FINALIZE after all VERIFYs is reconciled on the durable new channel.
 drop_multi_slot=2;drop_multi_op=Operation::ChannelFinalize;
 assert(g.request_channel(868500));multi_step(g,gr,nodes,35000);
 assert(!g.migrating()&&g.preferred_channel()==868500&&g.active_channel()==868500);
 drop_multi_slot=-1;drop_multi_op=Operation::None;multi_step(g,gr,nodes,250000);
 assert(g.online_nodes()==3&&r0.frequency==868500000&&r1.frequency==868500000&&r2.frequency==868500000);
 nodes[2].enabled=false;multi_step(g,gr,nodes,430000);
 assert(g.registered_nodes()==3&&g.online_nodes()==2&&!g.request_channel(869525));
 // The offline peer remains part of membership after a gateway reboot.
 Gateway restart;restart.set_scan_discovery(scan);restart.init(&gr,key,2);restart.set_discovery(true,true,"home");
 assert(restart.registered_nodes()==3&&restart.online_nodes()==0&&restart.slot(m2)==2&&!restart.request_channel(869525));
 n0.force_snapshot();n1.force_snapshot();multi_step(restart,gr,nodes,240000);
 assert(restart.registered_nodes()==3&&restart.online_nodes()==2&&restart.state(1).port==6055&&!restart.request_channel(869525));
 assert(!restart.forget_node(0));
 bool removed=false;for(unsigned i=0;i<60&&!removed;++i){removed=restart.forget_node(2);if(!removed)multi_step(restart,gr,nodes,1000);}
 assert(removed&&restart.registered_nodes()==2);
 Gateway after_remove;after_remove.set_scan_discovery(scan);after_remove.init(&gr,key,3);
 assert(after_remove.registered_nodes()==2&&after_remove.slot(m2)<0&&after_remove.slot(m1)==1);
 std::cout<<"PASS: three-node "<<(scan?"SCAN":"RENDEZVOUS")<<" enrollment, independent telemetry/keys/commands, stable API ports, unanimous prepare/commit/verify/finalize, rejection, offline member, reboot and explicit removal\n";
 fake_mac={1,2,3,4,5,6};
}
// A crash before the durable decision must recover the previous channel;
// a crash after the decision must recover the new one, even without FINALIZE.
static void test_multi_restart_hint(const Key &key,bool scan){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 nvs_values["lap_channel/preferred"]=868500;
 sx126x::SX126x gr,r0,r1;Gateway g;g.set_scan_discovery(scan);g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n0,n1;sensor::Sensor s0,s1;s0.state=1;s1.state=2;std::vector<SimPeer> nodes;
 auto enroll=[&](Node &n,sx126x::SX126x &radio,sensor::Sensor &sensor,const Mac &mac,const char *name){
  fake_mac=mac;device_namespace=std::string(name)+"/";n.set_scan_discovery(scan);n.init(&radio,key,&sensor,true,"home",name);nodes.push_back({&n,&radio,device_namespace});device_namespace.clear();
  multi_step(g,gr,nodes,100000);
 };
 enroll(n0,r0,s0,Mac{1,2,3,4,5,41},"hint-a");enroll(n1,r1,s1,Mac{1,2,3,4,5,42},"hint-b");
 assert(g.online_nodes()==2&&n0.associated()&&n1.associated());
 assert(air.empty());sx126x::SX126x fresh;Gateway recovered;recovered.set_scan_discovery(scan);recovered.init(&fresh,key,2);recovered.set_discovery(true,true,"home");
 recovered.announce_restart();multi_step(recovered,fresh,nodes,2000);
 assert(!n0.associated()&&!n1.associated());
 const uint32_t started=clock_ms-2000;
 for(unsigned i=0;i<300&&!(recovered.online_nodes()==2&&n0.associated()&&n1.associated());++i)multi_step(recovered,fresh,nodes,1000);
 assert(recovered.online_nodes()==2&&n0.associated()&&n1.associated()&&r0.frequency==868500000&&r1.frequency==868500000);
 assert(recovered.session_at(0).down!=recovered.session_at(1).down);
 std::cout<<"PASS: two-node "<<(scan?"SCAN":"RENDEZVOUS")<<" restart broadcast and independent reassociation without forced snapshots ("<<clock_ms-started<<" simulated ms)\n";
 fake_mac={1,2,3,4,5,6};
}
static void test_transaction_restart(const Key &key,bool scan,bool after_commit){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 nvs_values["lap_channel/preferred"]=868500;
 sx126x::SX126x gr,r0,r1;Gateway g;g.set_scan_discovery(scan);g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n0,n1;sensor::Sensor s0,s1;s0.state=1;s1.state=2;
 std::vector<SimPeer> nodes;
 auto enroll=[&](Node &n,sx126x::SX126x &radio,sensor::Sensor &sensor,const Mac &mac,const char *name){
  fake_mac=mac;device_namespace=std::string(name)+"/";n.set_scan_discovery(scan);n.init(&radio,key,&sensor,true,"home",name);nodes.push_back({&n,&radio,device_namespace});device_namespace.clear();
  multi_step(g,gr,nodes,100000);
 };
 enroll(n0,r0,s0,Mac{1,2,3,4,5,21},"restart-a");enroll(n1,r1,s1,Mac{1,2,3,4,5,22},"restart-b");
 assert(g.registered_nodes()==2&&g.online_nodes()==2&&r0.frequency==868500000&&r1.frequency==868500000);
 // At a rendezvous window the gateway may reject requests; retry explicitly while idle.
 bool started=false;for(unsigned i=0;i<60&&!started;++i){started=g.request_channel(868200);if(!started)multi_step(g,gr,nodes,1000);}
 assert(started);
 for(unsigned i=0;i<6000;++i){multi_step(g,gr,nodes,10);if(after_commit?g.preferred_channel()==868200:g.active_channel()==868200)break;}
 assert(g.migrating()&&g.active_channel()==868200&&g.preferred_channel()==(after_commit?868200u:868500u));
 // This is a phase boundary before the next transmission, not an in-flight SPI operation.
 assert(air.empty());
 sx126x::SX126x fresh;Gateway recovered;recovered.set_scan_discovery(scan);recovered.init(&fresh,key,2);recovered.set_discovery(true,true,"home");
 assert(recovered.active_channel()==(after_commit?868200u:868500u)&&recovered.registered_nodes()==2);
 multi_step(recovered,fresh,nodes,400000);
 assert(recovered.online_nodes()==2&&recovered.radio_associated()&&r0.frequency==recovered.active_channel()*1000u&&r1.frequency==recovered.active_channel()*1000u&&(!scan||fresh.frequency==r0.frequency));
 std::cout<<"PASS: "<<(scan?"SCAN":"RENDEZVOUS")<<" new peers on operating channel and gateway reboot "<<(after_commit?"after":"before")<<" durable migration decision\n";
 fake_mac={1,2,3,4,5,6};
}
static void test_phy_migration(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 sx126x::SX126x gr,r0,r1,r2;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n0,n1,n2;sensor::Sensor s0,s1,s2;s0.state=1;s1.state=2;s2.state=3;std::vector<SimPeer> nodes;
 auto enroll=[&](Node &n,sx126x::SX126x &radio,sensor::Sensor &sensor,const Mac &mac,const char *name){
  fake_mac=mac;device_namespace=std::string(name)+"/";n.init(&radio,key,&sensor,true,"home",name);nodes.push_back({&n,&radio,device_namespace});device_namespace.clear();multi_step(g,gr,nodes,100000);
 };
 enroll(n0,r0,s0,Mac{1,2,3,4,5,31},"phy-a");enroll(n1,r1,s1,Mac{1,2,3,4,5,32},"phy-b");
 assert(g.online_nodes()==2);
 const Phy slow{868400,125,9,8,32},wide{868400,250,8,6,16};
 assert(!g.request_profile(Phy{869525,250,7,5,8}));
 lora_radio_ctrl::LoraRadio manager;manager.set_radio(&gr);manager.set_gateway(&g);manager.setup();
 manager.choose_channel(6);manager.control(2,9);manager.control(3,8);manager.control(4,32);assert(!g.migrating()&&g.active_phy()==Phy{});manager.press(5);assert(g.migrating());multi_step(g,gr,nodes,22000);manager.loop();
 assert(!g.migrating()&&g.active_phy()==slow&&radio_phy(r0)==slow&&radio_phy(r1)==slow);
 g.power_at(0,8);multi_step(g,gr,nodes,4000);assert(n0.power()==8&&radio_phy(r0)==slow);
 enroll(n2,r2,s2,Mac{1,2,3,4,5,33},"phy-c");assert(g.online_nodes()==3&&radio_phy(r2)==slow);
 // New operation numbers ensure old clients cannot misinterpret a packed PHY as a frequency-only token.
 assert(g.request_profile(wide));multi_step(g,gr,nodes,30000);
 assert(!g.migrating()&&g.active_phy()==wide&&radio_phy(r0)==wide&&radio_phy(r1)==wide&&radio_phy(r2)==wide);
 drop_multi_slot=2;drop_multi_op=Operation::ProfileVerify;drop_multi_receipt=false;
 assert(g.request_profile(slow));multi_step(g,gr,nodes,35000);
 assert(!g.migrating()&&g.active_phy()==wide);
 drop_multi_slot=-1;drop_multi_op=Operation::None;multi_step(g,gr,nodes,400000);
 assert(g.online_nodes()==3&&radio_phy(r0)==wide&&radio_phy(r1)==wide&&radio_phy(r2)==wide);
 sx126x::SX126x fresh;Gateway recovered;recovered.init(&fresh,key,2);recovered.set_discovery(true,true,"home");
 assert(recovered.active_phy()==wide&&recovered.registered_nodes()==3);
 for(auto &peer:nodes){peer.node->force_snapshot();}
 multi_step(recovered,fresh,nodes,400000);
 assert(recovered.online_nodes()==3&&radio_phy(r0)==wide&&radio_phy(r1)==wide&&radio_phy(r2)==wide);
 assert(recovered.request_profile(Phy{}));multi_step(recovered,fresh,nodes,30000);
 assert(!recovered.migrating()&&recovered.active_phy()==Phy{}&&radio_phy(r0)==Phy{}&&radio_phy(r1)==Phy{}&&radio_phy(r2)==Phy{});
 std::cout<<"PASS: three-node shared PHY migration, combined frequency/SF/BW/CR/preamble changes, rendezvous handoff, failed VERIFY rollback, durable restore and bootstrap return\n";
 fake_mac={1,2,3,4,5,6};
}
static void test_scan_profiles(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 const Phy target{868400,125,8,5,8};
 sx126x::SX126x gr,r0;Gateway g;g.set_scan_discovery(true);g.set_scan_presets(3);g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n;sensor::Sensor sensor;sensor.state=1;
 n.set_scan_discovery(true);n.set_scan_presets(1);n.init(&r0,key,&sensor,true);step(g,n,gr,r0,12000,key);
 assert(g.radio_associated()&&!g.request_profile(Phy{868400,125,9,5,8}));
 assert(g.request_profile(target));step(g,n,gr,r0,12000,key);assert(!g.migrating()&&g.active_phy()==Phy{}&&radio_phy(r0)==Phy{});
 n.set_scan_presets(3);assert(g.request_profile(target));step(g,n,gr,r0,20000,key);
 assert(!g.migrating()&&g.active_phy()==target&&radio_phy(r0)==target);
 // Reboot to bootstrap hardware settings and sweep the finite catalog.
 Node cold;sx126x::SX126x fresh;cold.set_scan_discovery(true);cold.set_scan_presets(3);cold.init(&fresh,key,&sensor,true);
 expect_gateway_frequency=868400000;step(g,cold,gr,fresh,180000,key);expect_gateway_frequency=0;
 assert(g.radio_associated()&&radio_phy(fresh)==target&&radio_phy(gr)==target&&g.session().request.boot>1);
 sx126x::SX126x reboot_radio;Gateway reboot;reboot.set_scan_discovery(true);reboot.set_scan_presets(3);reboot.init(&reboot_radio,key,2);reboot.set_discovery(true,true,"home");assert(reboot.active_phy()==target);
 cold.force_snapshot();step(reboot,cold,reboot_radio,fresh,120000,key);
 assert(reboot.radio_associated()&&radio_phy(fresh)==target&&radio_phy(reboot_radio)==target);
 std::cout<<"PASS: SCAN catalog consensus, peer-specific rejection, cold scan across modulation, gateway durable restore without windows\n";
}
static void test_restart_hint(const Key &key,bool scan){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 const Phy target{868400,125,8,5,8};nvs_values["lap_channel/preferred"]=phy_code(target);
 sx126x::SX126x gr,nr;Gateway g;g.set_scan_discovery(scan);g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n;sensor::Sensor sensor;sensor.state=1;n.set_scan_discovery(scan);n.init(&nr,key,&sensor,true);
 step(g,n,gr,nr,180000,key);assert(g.radio_associated()&&n.associated()&&radio_phy(nr)==target);
 auto make_hint=[&](uint32_t epoch,const Mac &mac,const Key &root,const std::string &network,bool mode){
  JoinMessage j;j.kind=JoinKind::Restart;j.network=network;j.scan=mode;if(mode)j.profile.set_phy(target);
  auto raw=encode_join(j);Header h{mac,epoch,500,0,1,DISCOVERY_VERSION};Key k;Bytes b;
  assert(discovery_key(root,mac,true,k)&&seal(k,h,raw.data(),raw.size(),b));return b;
 };
 Key bad=key;bad[0]^=1;Mac other=gateway_mac;other[0]^=1;
 for(auto b:{make_hint(1,gateway_mac,key,"home",scan),make_hint(2,gateway_mac,bad,"home",scan),make_hint(2,other,key,"home",scan),make_hint(2,gateway_mac,key,"other",scan),make_hint(2,gateway_mac,key,"home",!scan)}){
  n.receive_packet(b,-90,10);assert(n.associated());
 }
 auto tampered=make_hint(2,gateway_mac,key,"home",scan);tampered.back()^=1;n.receive_packet(tampered,-90,10);assert(n.associated());
 // Reboot with a live node, without forcing a snapshot or resetting its clock.
 assert(air.empty());sx126x::SX126x fresh;Gateway recovered;recovered.set_scan_discovery(scan);recovered.init(&fresh,key,2);recovered.set_discovery(true,true,"home");
 auto count=restart_count;recovered.announce_restart();step(recovered,n,fresh,nr,2000,key);
 assert(restart_count>count&&!n.associated());
 step(recovered,n,fresh,nr,100000,key);assert(recovered.radio_associated()&&n.associated()&&radio_phy(nr)==target&&restart_count<=count+3);
 n.receive_packet(last_restart,-90,10);assert(n.associated()); // same-epoch replay
 n.receive_packet(make_hint(1,gateway_mac,key,"home",scan),-90,10);assert(n.associated());
 recovered.ping();step(recovered,n,fresh,nr,4000,key);assert(recovered.state().command_status.find("Confirmed")==0);
 lora_radio_ctrl::LoraRadio manager;text_sensor::TextSensor budget_sensor;manager.set_radio(&fresh);manager.set_gateway(&recovered);manager.set_airtime_sensor(&budget_sensor);manager.setup();manager.loop();
 assert(budget_sensor.published==recovered.airtime_status(clock_ms)&&budget_sensor.published.find("ms remaining")!=std::string::npos);
 std::cout<<"PASS: authenticated bounded restart hint, "<<(scan?"SCAN":"RENDEZVOUS")<<" recovery without forced snapshot, wrong key/MAC/network/mode and stale/tampered hint rejection\n";
}
static void test_restart_admission(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();
 sx126x::SX126x radio;Gateway empty;empty.init(&radio,key,1);empty.announce_restart();clock_ms=1000;empty.loop();assert(air.empty());
 SnapshotWatermark member;assert(member.restore()&&member.enroll(Header{fake_mac,1,1,0,1}));
 Gateway g;g.init(&radio,key,2);g.set_restart_announcements(false);g.announce_restart();clock_ms+=1000;g.loop();assert(air.empty());
 g.set_restart_announcements(true);g.deny_airtime();g.announce_restart();clock_ms+=1000;g.loop();assert(air.empty());
 clock_ms+=31000;g.set_policy(10,36000);g.loop();assert(air.empty());
 std::cout<<"PASS: restart hints suppressed without enrolled members, when disabled, with exhausted budget and after bounded window\n";
}
static void test_airtime_recovery(const Key &key){
 // Actual RC6 field failure: full debt on cold boot prevents any JOIN TX.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 nvs_values["lap_node_air/airtime"]=36000;
 sx126x::SX126x gr,nr;Gateway g;Node n;sensor::Sensor s;s.state=3.8;
 g.init(&gr,key,1);g.set_discovery(true,true,"home");n.init(&nr,key,&s,true);
 g.set_lab_override_allowed(true);assert(!g.set_airtime_override(true)&&!n.set_airtime_override(true));
 step(g,n,gr,nr,30000,key);assert(!n.associated()&&!g.radio_associated());
 // Time expiry, not a reset, restores compliant transmission eligibility.
 clock_ms=3605000;step(g,n,gr,nr,30000,key);assert(n.associated()&&g.state().airtime&&!g.state().lab_override_allowed);
 assert(g.state().airtime_limit.value==36000);
 g.lab_command(true);step(g,n,gr,nr,1000,key);assert(!n.override_active());
 // Lab policy alone never auto-enables. A deliberate local action works offline.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;nvs_values["lap_node_air/airtime"]=36000;
 sx126x::SX126x gr2,nr2;Gateway lab;Node tracker;lab.init(&gr2,key,1);lab.set_discovery(true,true,"home");lab.set_policy(10,36000,2);lab.set_lab_override_allowed(true);
 tracker.init(&nr2,key,&s,true,"home","tracker",true);assert(!tracker.override_active());
 step(lab,tracker,gr2,nr2,20000,key);assert(!tracker.associated());
 assert(tracker.set_airtime_override(true)&&lab.set_airtime_override(true));
 step(lab,tracker,gr2,nr2,30000,key);assert(tracker.associated()&&lab.state().lab_override_allowed&&lab.state().airtime_override.value==1);
 assert(lab.state().airtime_used.value>=36000&&lab.state().airtime_limit.value==3600000);
 lab.lab_command(false);step(lab,tracker,gr2,nr2,10000,key);assert(!tracker.override_active()); // receipt may be blocked by normal debt
 lab.lab_command(true);step(lab,tracker,gr2,nr2,10000,key);assert(tracker.override_active()&&lab.state().airtime_override.value==1);
 std::cout<<"PASS: exhausted cold boot recovers after expiry; EU868 override denied; opt-in laboratory local recovery, authenticated remote disable/enable and diagnostic receipts\n";
}
static void test_rf_bench(const Key &key){
#if !LAP_NATIVE_ASYNC
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;clock_us_extra=0;bench_log.clear();
 sx126x::SX126x radio;Gateway gw;gw.init(&radio,key,1);
 lora_gateway_survey::GatewaySurvey survey;text_sensor::TextSensor status;survey.set_gateway(&gw);survey.set_busy_gpio(13);survey.set_dio1_gpio(14);survey.set_status(&status);survey.setup();
 const auto nvs_before=nvs_values;const auto tx_before=gw.radio_tx_count();
 survey.start_benchmark();
 for(unsigned i=0;i<200000&&status.published.find("Gateway mode - RF benchmark complete")!=0;++i){clock_ms+=HighFrequencyLoopRequester::active?1:16;gw.loop();survey.loop();}
 assert(!gw.survey_owned()&&radio.packet_type==1&&radio.frequency==868300000&&HighFrequencyLoopRequester::active==0);
 assert(status.published.find("Gateway mode - RF benchmark complete")==0&&gw.radio_tx_count()==tx_before&&nvs_values==nvs_before);
 unsigned results=0,traces=0,metrics=0;for(auto &l:bench_log){if(l.find("RF_BENCH_RESULT")==0){++results;assert(l.find("bins=141")!=std::string::npos);}if(l.find("RF_BENCH_TRACE")==0)++traces;if(l.find("RF_BENCH_METRIC")==0)++metrics;}
 assert(results==28&&traces==28*6&&metrics==28*lora_gateway_survey::rf_bench::COUNT);
 bool gfsk=false,xosc=false;for(auto &f:radio.spi_frames){assert(f[0]==0x80||f[0]==0x08||f[0]==0x02||f[0]==0x8b||f[0]==0x86||f[0]==0x82||f[0]==0x15||f[0]==0x8a||f[0]==0x8c||f[0]==0x11);gfsk|=f[0]==0x8a&&f[1]==0;xosc|=f[0]==0x80&&f[1]==1;}
 assert(gfsk&&xosc);
 survey.start_benchmark();survey.loop();assert(gw.survey_owned());survey.stop();assert(!gw.survey_owned()&&HighFrequencyLoopRequester::active==0);
 survey.start_benchmark();survey.loop();radio.bad_survey_sample=true;for(int i=0;i<100;++i){++clock_ms;gw.loop();survey.loop();}assert(!gw.survey_owned()&&radio.packet_type==1&&HighFrequencyLoopRequester::active==0);radio.bad_survey_sample=false;
 // Exercise Stop and recovery while the modem really is in GFSK, not only LoRa.
 survey.start_benchmark();for(unsigned i=0;i<200000&&radio.packet_type!=0;++i){clock_ms+=HighFrequencyLoopRequester::active?1:16;gw.loop();survey.loop();}
 assert(gw.survey_owned()&&radio.packet_type==0);survey.stop();assert(!gw.survey_owned()&&radio.packet_type==1&&HighFrequencyLoopRequester::active==0);
 dio_gpio=true;survey.start_benchmark();for(int i=0;i<18001;++i){clock_ms+=10;gw.loop();survey.loop();}assert(!gw.survey_owned()&&status.published.find("Gateway mode - RF benchmark timeout")==0);dio_gpio=false;
 std::cout<<"PASS: RF benchmark 28 full 141-bin runs, 168 trace chunks, RX-only SPI allowlist, GFSK/XOSC, zero gateway TX/NVS changes, Stop/read error/acquisition deadline, loop release\n";
#else
 (void)key;
#endif
}
static void test_fast_monitor(const Key &key){
#if !LAP_NATIVE_ASYNC
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;clock_us_extra=0;
 sx126x::SX126x radio;Gateway gw;gw.init(&radio,key,1);
 class InstrumentedSurvey:public lora_gateway_survey::GatewaySurvey {public:
  unsigned acquired()const{return acquired_;}unsigned published()const{return published_;}
  unsigned profile()const{return profile_;}uint32_t first()const{return first_;}
  const std::vector<uint8_t>& hold()const{return hold_;}
 } survey;
 text_sensor::TextSensor status,perf;std::array<text_sensor::TextSensor,6> chunks;std::array<text_sensor::TextSensor,2> hold;
 survey.set_gateway(&gw);survey.set_busy_gpio(13);survey.set_dio1_gpio(14);survey.set_status(&status);survey.set_performance(&perf);
 for(unsigned i=0;i<6;++i)survey.set_chunk(i,&chunks[i]);
 for(unsigned i=0;i<2;++i)survey.set_hold_chunk(i,&hold[i]);
 survey.set_monitor_timeout(1800);survey.setup();
 survey.control(2,25);survey.start(false);assert(!gw.survey_owned()&&status.published=="Gateway mode - invalid survey settings");
 survey.control(2,50);survey.choose_profile(0);survey.set_publish_fps(1);
 const auto tx=gw.radio_tx_count();const auto nvs=nvs_values;
 survey.start(false);survey.loop();assert(gw.survey_owned()&&radio.packet_type==0&&HighFrequencyLoopRequester::active==1);
 survey.choose_profile(3);survey.control(0,868000);assert(survey.profile()==0&&survey.first()==863000);
 for(unsigned i=0;i<1000000&&survey.acquired()<1000;++i){
  // One high-energy sweep among skipped frames must survive in Max Hold.
  radio.survey_raw=survey.acquired()>=1&&survey.acquired()<=3?100:220;
  ++clock_ms;gw.loop();survey.loop();
 }
 assert(survey.acquired()>=1000&&survey.published()>1&&survey.published()<survey.acquired());
 assert(survey.hold().size()==141&&std::all_of(survey.hold().begin(),survey.hold().end(),[](uint8_t x){return x==100;}));
 assert(hold[0].published.find("64646464")!=std::string::npos&&hold[1].published.find("64646464")!=std::string::npos);
 assert(gw.survey_owned()&&gw.radio_tx_count()==tx&&nvs_values==nvs&&radio.packet_type==0);
 for(const auto &f:radio.spi_frames)assert(f[0]==0x80||f[0]==0x08||f[0]==0x02||f[0]==0x8b||f[0]==0x86||f[0]==0x82||f[0]==0x8a||f[0]==0x8c||f[0]==0x11||f[0]==0x15);
 survey.stop();assert(!gw.survey_owned()&&radio.packet_type==1&&HighFrequencyLoopRequester::active==0);
 survey.control(0,869400);survey.control(1,869650);survey.control(2,25);
 for(unsigned p=0;p<4;++p){survey.choose_profile(p);survey.choose_bw(p);survey.start(true);
  for(int i=0;i<10000&&status.published!="Gateway mode - sweep complete";++i){++clock_ms;gw.loop();survey.loop();}
  assert(survey.acquired()==1&&survey.published()==1&&!gw.survey_owned()&&radio.packet_type==1);
  assert(perf.published.find("1 acquired; 1 published;")==0);
  assert(chunks[0].published.find(":869400:25:11:")!=std::string::npos);
  assert(survey.hold().size()==11&&survey.hold()[0]==220);
 }
 std::cout<<"PASS: 1000 full 141-bin GFSK sweeps, publication throttle, hold across skipped frames, runtime validation and locking, four profiles/BWs, narrow scan, zero TX/NVS writes, restore LoRa\n";
#else
 (void)key;
#endif
}
static void test_site_survey(const Key &key){
#if !LAP_NATIVE_ASYNC
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;clock_us_extra=0;
 sx126x::SX126x radio;Gateway gw;gw.init(&radio,key,1);
 class Site:public lora_gateway_survey::GatewaySurvey {public:
  bool listening()const{return site_listening_;}unsigned index()const{return site_index_;}
  bool active()const{return site_active_;}const auto &stats()const{return site_stats_;}
  bool forbidden(){return write({0x83,0,0,0})||write({0x0d,0x08,0xac,0,0});}
 } survey;
 text_sensor::TextSensor status,summary;std::array<text_sensor::TextSensor,5> results;
 survey.set_gateway(&gw);survey.set_busy_gpio(13);survey.set_dio1_gpio(14);survey.set_status(&status);survey.set_site_summary(&summary);survey.set_site_dwell(5);
 for(unsigned i=0;i<results.size();++i)survey.set_site_result(i,&results[i]);
 survey.setup();survey.start_site();survey.loop();assert(gw.survey_owned()&&survey.listening());
 const auto tx=gw.radio_tx_count();const auto nvs=nvs_values;assert(!survey.forbidden());
 for(unsigned i=0;i<6000&&survey.active();++i){
  clock_ms+=10;gw.loop();if(survey.listening()&&i%100==0){radio.site_irq=survey.index()==2?0x0042:0x0016;
   if(survey.index()==0){radio.site_payload.assign(40,0);radio.site_payload[0]=0x4c;radio.site_payload[1]=4;radio.site_payload[8]=radio.site_payload[12]=radio.site_payload[17]=1;}
   else if(survey.index()==4){radio.site_payload={0x15,0,1,2,3};}
   else{radio.site_payload.assign(20,0);radio.site_payload[0]=radio.site_payload[4]=radio.site_payload[8]=1;radio.site_payload[12]=0x63;}
  }survey.loop();
  if(survey.active())assert(gw.survey_owned()&&gw.radio_tx_count()==tx);
 }
 assert(!survey.active()&&!gw.survey_owned()&&radio.packet_type==1&&radio.site_sync==0x1424&&nvs_values==nvs);
 assert(summary.published.find("complete; operational restored")==0);
 for(unsigned i=0;i<results.size();++i){auto &r=survey.stats()[i];assert(r.observed_ms>=10000&&r.observed_ms<10100);assert(i==2?(r.errors>0&&r.rx_ok==0):(r.rx_ok>0&&r.has_peak));assert(results[i].published.size()<255);assert(r.matched==r.rx_ok&&r.other==0&&r.unread==0);}
 for(const auto &f:radio.spi_frames){assert(f[0]!=0x83&&f[0]!=0xd1&&f[0]!=0xd2);if(f[0]==0x1e)assert(f.size()<=21);if(f[0]==0x0d)assert(f.size()==5&&f[1]==7&&f[2]==0x40);if(f[0]==0x08)assert(f.size()==9&&std::all_of(f.begin()+3,f.end(),[](uint8_t x){return x==0;}));}
 survey.start_site();survey.loop();assert(gw.survey_owned());survey.stop();assert(!gw.survey_owned()&&summary.published.find("stopped;")==0);
 survey.set_site_profile(4,"Custom MeshCore",869600,62500,3,8,4,16,0x1424,3);
 survey.start_site();survey.loop();assert(gw.survey_owned());survey.stop();assert(results[4].published.find("Custom MeshCore |")==0);
 survey.start_site();survey.loop();radio.site_payload.assign(40,0);radio.site_irq=0x0016;radio.bad_site_buffer=true;clock_ms+=20;survey.loop();assert(!gw.survey_owned()&&survey.stats()[0].unread==1);radio.bad_site_buffer=false;
 survey.start_site();survey.loop();radio.site_payload.assign(40,0);radio.site_irq=0x0016;clock_ms+=20;survey.loop();assert(survey.stats()[0].rx_ok==1&&survey.stats()[0].other==1&&survey.stats()[0].matched==0);survey.stop();
 survey.set_site_profile(1,"Custom generic",869500,250000,5,9,1,16,0x1424,0);
 survey.start_site();survey.loop();for(unsigned i=0;i<600&&survey.index()==0;++i){clock_ms+=10;gw.loop();survey.loop();}survey.loop();assert(survey.index()==1&&survey.listening());
 const auto frame_count=radio.spi_frames.size();radio.site_payload.assign(20,0);radio.site_irq=0x0016;clock_ms+=20;survey.loop();assert(survey.stats()[1].other==1&&survey.stats()[1].matched==0);for(size_t i=frame_count;i<radio.spi_frames.size();++i)assert(radio.spi_frames[i][0]!=0x13&&radio.spi_frames[i][0]!=0x1e);survey.stop();
 survey.start_site();survey.loop();radio.bad_site_irq=true;clock_ms+=20;survey.loop();assert(!gw.survey_owned()&&summary.published.find("IRQ read error;")==0);radio.bad_site_irq=false;
 dio_gpio=true;survey.start_site();for(int i=0;i<8100;++i){clock_ms+=10;gw.loop();survey.loop();}dio_gpio=false;assert(!survey.active()&&!gw.survey_owned()&&summary.published.find("timeout - partial;")==0);
 std::cout<<"PASS: site survey five candidate PHYs / two visits, passive IRQ metadata, error distinction, dwell, zero TX, sync/profile restore, stop/error/timeout, bounded header reads and candidate matches\n";
#else
 (void)key;
#endif
}
static void test_shared_survey(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x radio;Gateway gw;gw.init(&radio,key,1);
 lora_gateway_survey::GatewaySurvey survey;text_sensor::TextSensor status;std::array<text_sensor::TextSensor,6> chunks;
 survey.set_gateway(&gw);survey.set_busy_gpio(13);survey.set_dio1_gpio(14);survey.set_status(&status);
 for(unsigned i=0;i<6;++i)survey.set_chunk(i,&chunks[i]);
 survey.set_plan(868250,868350,50,3,4,10,5,1500,190);survey.setup();
#if LAP_NATIVE_ASYNC
 assert(survey.is_failed()&&!gw.survey_owned());std::cout<<"PASS: shared survey explicitly disabled on unqualified native async driver\n";
#else
 assert(!survey.is_failed()&&status.published=="Gateway mode - idle");
 survey.start(true);dio_gpio=true;for(int i=0;i<150;++i){++clock_ms;gw.loop();survey.loop();}assert(!gw.survey_owned()&&radio.spi_frames.empty());dio_gpio=false;
 for(int i=0;i<500;++i){++clock_ms;gw.loop();survey.loop();}
 assert(!gw.survey_owned()&&status.published=="Gateway mode - sweep complete"&&radio.frequency==868300000&&radio.packet_type==1);
 assert(chunks[0].published=="1234:1:868250:50:3:c8c8c800c8c8c800c8c8c800");
 for(const auto &f:radio.spi_frames)assert(f[0]!=0x83&&f[0]!=0xd1&&f[0]!=0xd2);
 survey.start(false);survey.loop();assert(gw.survey_owned()&&radio.packet_type==0&&!gw.can_apply_local_power()&&!gw.request_profile(Phy{868500,125,7,5,8}));survey.stop();assert(!gw.survey_owned());
 survey.start(true);radio.bad_survey_sample=true;for(int i=0;i<80;++i){++clock_ms;gw.loop();survey.loop();}assert(!gw.survey_owned()&&status.published=="Survey RSSI read failed");radio.bad_survey_sample=false;
 survey.start(true);survey.loop();radio.bad_restore_sample=true;survey.stop();assert(gw.survey_owned()&&status.published.find("Radio restore failed")==0);radio.bad_restore_sample=false;
 for(int i=0;i<5100;++i){++clock_ms;gw.loop();survey.loop();}assert(!gw.survey_owned()&&status.published=="Gateway mode - restored after error");
 survey.set_plan(863000,865000,50,3,4,10,5,1500,190);survey.start(false);
 for(int i=0;i<7000&&chunks[0].published.find("1234:2:")!=0;++i){++clock_ms;gw.loop();survey.loop();}assert(chunks[0].published.find("1234:2:")==0&&gw.survey_owned());
 for(int i=0;i<7000&&chunks[0].published.find("1234:3:")!=0;++i){++clock_ms;gw.loop();survey.loop();}assert(chunks[0].published.find("1234:3:")==0&&gw.survey_owned());survey.stop();assert(!gw.survey_owned());
 // Overlong exclusive scan must abort without publishing an incomplete frame.
 const auto prior_frame=chunks[0].published;
 survey.set_plan(863000,870000,50,3,32,15,10,1500,190);survey.set_monitor_timeout(30);survey.start(true);
 // Artificially starve the scheduler to exercise the deadline before completion.
 for(int i=0;i<31;++i){clock_ms+=1000;gw.loop();survey.loop();}
 assert(!gw.survey_owned()&&status.published=="Gateway mode - monitor safety timeout"&&chunks[0].published==prior_frame);
 // Continuous monitoring retains ownership through multiple frames and exits at the absolute deadline.
 survey.set_plan(868250,868350,50,3,4,10,5,1500,190);survey.start(false);survey.loop();assert(gw.survey_owned());
 const auto continuous_tx=gw.radio_tx_count();
 for(int i=0;i<30500;++i){++clock_ms;gw.loop();survey.loop();}
 assert(!gw.survey_owned()&&status.published=="Gateway mode - monitor safety timeout"&&gw.radio_tx_count()==continuous_tx&&chunks[0].published!=prior_frame);
 // The same deadline also bounds a request that never acquires the radio.
 dio_gpio=true;survey.start(false);
 for(int i=0;i<30500;++i){++clock_ms;gw.loop();survey.loop();}
 assert(!gw.survey_owned()&&status.published=="Gateway mode - monitor safety timeout");dio_gpio=false;
 std::cout<<"PASS: continuous monitor deadline and acquisition timeout; no radio TX during monitor\n";
 // BUSY becoming stuck after a lease starts is bounded; no TX until RX is verified.
 survey.set_plan(868250,868350,50,3,4,10,5,1500,190);survey.start(true);survey.loop();assert(gw.survey_owned());busy_gpio=true;
 for(int i=0;i<80;++i){++clock_ms;gw.loop();survey.loop();}assert(gw.survey_owned()&&status.published.find("Radio restore failed")==0);busy_gpio=false;
 for(int i=0;i<5100;++i){++clock_ms;gw.loop();survey.loop();}assert(!gw.survey_owned());
 std::cout<<"PASS: bounded single sweep, no incomplete publication, BUSY failure and fail-closed restoration\n";
 // Verify live transport and restoration of a non-bootstrap committed PHY.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x gr,nr;Gateway linked;Node node;sensor::Sensor sens;sens.state=3.8;
 linked.init(&gr,key,1);linked.set_discovery(true,true,"home");node.init(&nr,key,&sens,true);
 step(linked,node,gr,nr,30000,key);assert(linked.radio_associated());
 const Phy target{868400,125,8,5,8};assert(linked.request_profile(target));step(linked,node,gr,nr,16000,key);assert(linked.active_phy()==target&&linked.radio_associated());
 lora_gateway_survey::GatewaySurvey live;live.set_gateway(&linked);live.set_busy_gpio(13);live.set_dio1_gpio(14);live.set_status(&status);live.set_plan(868250,868350,50,3,4,10,5,1500,190);live.setup();
 live.start(false);for(int i=0;i<2500&&!linked.survey_owned();++i){step(linked,node,gr,nr,10,key);live.loop();}
 assert(linked.survey_owned());const auto saved=nvs_values["lap_channel/preferred"];const auto tx_before=command_tx;const auto rf_before=linked.radio_tx_count();const auto budget_before=linked.airtime_status(clock_ms);linked.ping();live.loop();
 assert(linked.state().command_status=="Radio in monitor mode; retry after Stop");
 node.force_snapshot();
 for(int i=0;i<300;++i){step(linked,node,gr,nr,10,key);live.loop();}
 assert(linked.survey_owned()&&command_tx==tx_before&&linked.radio_tx_count()==rf_before&&linked.airtime_status(clock_ms)==budget_before);
 live.stop();assert(!linked.survey_owned()&&linked.active_phy()==target&&nvs_values["lap_channel/preferred"]==saved);
 step(linked,node,gr,nr,30000,key);assert(linked.radio_associated());linked.ping();step(linked,node,gr,nr,10000,key);assert(command_tx>tx_before&&linked.state().command_status.find("Confirmed")==0);
 std::cout<<"PASS: continuous monitor rejects commands, zero gateway TX and airtime, restore committed PHY/NVS and live Ping after Stop\n";
 std::cout<<"PASS: actual shared survey scheduler, exclusive lease, DIO gating, no TX, sweep chunks, migration/power guard, error restoration and continuous exclusive sweeps\n";
#endif
}
static void test_auto_catalog(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};
 sensor::Sensor speed,battery,hidden,excluded,disabled,unready;
 speed.object_id="speed";speed.name="Speed";speed.unit="km/h";speed.device_class="speed";speed.decimals=1;speed.state=17;
 battery.object_id="battery_voltage";battery.name="Battery voltage";battery.unit="V";battery.device_class="voltage";battery.decimals=2;battery.state=3.8f;
 hidden.object_id="hidden";hidden.name="Hidden";hidden.internal=true;
 disabled.object_id="disabled";disabled.name="Disabled";disabled.disabled=true;
 excluded.object_id="excluded";excluded.name="Excluded";
 unready.object_id="temperature";unready.name="Temperature";unready.unit="°C";unready.valid=false;
 App.sensors={&speed,&excluded,&hidden,&battery,&disabled,&unready};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");
 Node n;n.exclude_sensor(&excluded);n.init_auto(&nr,key);assert(!n.is_failed());
 assert(n.catalog().name=="auto-node"&&n.catalog().friendly=="Auto node"&&n.catalog().fields.size()==3);
 assert(n.catalog().fields[0].id=="battery_voltage"&&n.catalog().fields[1].id=="speed"&&n.catalog().fields[2].id=="temperature");
 assert(n.catalog().fields[0].unit=="V"&&n.catalog().fields[0].cls=="voltage"&&n.catalog().fields[0].decimals==2);
 step(g,n,gr,nr,25000,key);assert(g.state().online&&n.associated());
 assert(g.state().sensors[0].id=="battery_voltage"&&g.state().sensors[0].key==p::entity_key("battery_voltage"));
 assert(g.state().sensors[1].valid()&&g.state().sensors[1].value==17&&!g.state().sensors[2].valid()&&g.state().sensors[2].device_class.empty());
 unready.valid=true;unready.state=21.5f;battery.state=4.0f;n.force_snapshot();step(g,n,gr,nr,5000,key);
 assert(g.state().sensors[2].valid()&&g.state().sensors[2].value==21.5f&&g.state().sensors[0].value==4.0f);
 std::reverse(App.sensors.begin(),App.sensors.end());Node reordered;reordered.set_auto_discovery(true);reordered.exclude_sensor(&excluded);assert(reordered.prepare());assert(schema_fingerprint(n.catalog())==schema_fingerprint(reordered.catalog()));
 n.set_nmea_fix_guard(true);n.force_snapshot();step(g,n,gr,nr,5000,key);assert(!g.state().sensors[1].valid());
 auto nv=nvs_values;auto tx=air.size();App.sensors={&battery,&battery};Node duplicate;duplicate.init_auto(&nr,key);assert(duplicate.is_failed()&&nvs_values==nv&&air.size()==tx);
 App.sensors={};Node empty;empty.set_auto_discovery(true);assert(!empty.prepare());
 Snapshot invalid=n.catalog();invalid.fields[0].id="proxy_ping";assert(lora_api_node::validate_catalog(invalid));
 invalid=n.catalog();invalid.fields[0].name=std::string(64,'x');assert(lora_api_node::validate_catalog(invalid));
 invalid=n.catalog();invalid.fields.clear();for(int i=0;i<17;i++)invalid.fields.push_back({"s"+std::to_string(i),"Sensor","","",0,0});assert(lora_api_node::validate_catalog(invalid));
 invalid=n.catalog();invalid.fields.clear();for(int i=0;i<16;i++)invalid.fields.push_back({"s"+std::to_string(i),std::string(63,'x'),"","",0,0});assert(lora_api_node::validate_catalog(invalid));
 App.sensors.clear();air.clear();std::cout<<"PASS: automatic catalog, native metadata, deterministic ordering, exclusions, unchanged wire/gateway, compact values, GNSS opt-in and fail-closed descriptor validation\n";
}
static void test_typed_catalog(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};
 sensor::Sensor temperature;temperature.object_id="temp";temperature.name="Temperature";temperature.state=20;
 binary_sensor::BinarySensor door,hidden;door.object_id="door";door.name="Door";door.device_class="door";door.state=false;hidden.object_id="hidden";hidden.name="Hidden";hidden.internal=true;
 text_sensor::TextSensor msg,excluded;msg.object_id="message";msg.name="Message";msg.state="Ready";excluded.object_id="excluded";excluded.name="Excluded";
 App.sensors={&temperature};App.binary_sensors={&door,&hidden};App.text_sensors={&msg,&excluded};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.exclude_entity("excluded");n.init_auto(&nr,key);assert(!n.is_failed()&&n.catalog().fields.size()==3);
 step(g,n,gr,nr,25000,key);assert(g.radio_associated()&&g.state().online);
 auto &v=g.state().sensors;assert(v[0].kind==EntityKind::Binary&&v[0].valid()&&v[0].value==0&&v[1].kind==EntityKind::Text&&v[1].text=="Ready"&&v[1].valid()&&v[2].value==20);
 assert(p::sensor_info(v[0]).type==12&&p::sensor_info(v[1]).type==18&&p::sensor_state(v[0]).type==21&&p::sensor_state(v[1]).type==27);
 door.state=true;msg.state="";temperature.state=21;n.force_snapshot();step(g,n,gr,nr,6000,key);assert(v[0].value==1&&v[1].valid()&&v[1].text.empty()&&v[2].value==21);
 door.valid=false;msg.state=std::string(65,'x');n.force_snapshot();step(g,n,gr,nr,6000,key);assert(!v[0].valid()&&!v[1].valid()&&v[2].valid());
 App.sensors.clear();App.binary_sensors.clear();App.text_sensors.clear();air.clear();std::cout<<"PASS: end-to-end typed automatic discovery, exclusions, compact binary/text values, missing state and oversized text isolation\n";
}
static void test_lab_channels(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};
 sensor::Sensor temp;temp.state=20;sx126x::SX126x gr,nr;Gateway g;Node n;
 g.set_policy(14,36000,2);g.add_lab_channel(868300);g.add_lab_channel(865000);g.add_lab_channel(869525);
 g.init(&gr,key,1);g.set_discovery(true,true,"home");n.init(&nr,key,&temp,true,"home","tracker",true);
 step(g,n,gr,nr,25000,key);assert(g.radio_associated());
 const Phy target{865000,250,8,5,8};assert(g.request_profile(target));step(g,n,gr,nr,15000,key);assert(!g.migrating()&&g.active_phy()==Phy{}); // local node has not opted into the extended channel
 n.add_lab_channel(868300);n.add_lab_channel(865000);n.add_lab_channel(869525);
 assert(g.request_profile(target));step(g,n,gr,nr,16000,key);assert(!g.migrating()&&g.active_phy()==target&&nr.frequency==865000000&&g.radio_associated());
 assert(nvs_values["lap_channel/preferred"]==phy_code(target));
 air.clear();Gateway restarted;restarted.set_policy(14,36000,2);restarted.add_lab_channel(868300);restarted.add_lab_channel(865000);restarted.add_lab_channel(869525);restarted.init(&gr,key,2);restarted.set_discovery(true,true,"home");
 assert(restarted.active_phy()==target);n.force_snapshot();step(restarted,n,gr,nr,150000,key);assert(restarted.radio_associated()&&restarted.active_phy()==target&&nr.frequency==865000000);
 assert(restarted.request_profile(Phy{}));step(restarted,n,gr,nr,18000,key);assert(restarted.active_phy()==Phy{}&&nr.frequency==868300000);
 assert(restarted.request_profile({869525,250,7,5,8}));step(restarted,n,gr,nr,16000,key);assert(restarted.active_channel()==869525&&nr.frequency==869525000);
 air.clear();std::cout<<"PASS: laboratory migration rejection/commit, persisted extended PHY, restart rendezvous, return to bootstrap and lab-only bandwidth at 869.525 MHz\n";
}
class SimSwitch:public switch_::Switch {public:unsigned calls=0;void write_state(bool v)override{state=v;valid=true;++calls;}};
class SimButton:public button::Button {public:unsigned calls=0;void press_action()override{++calls;}};
class SimNumber:public number::Number {public:unsigned calls=0;void control(float v)override{publish_state(v);++calls;}};
static void test_actuators(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 SimSwitch relay,hidden;relay.object_id="relay";relay.name="Relay";hidden.object_id="internal_switch";hidden.name="Internal";hidden.internal=true;
 SimButton trigger,unlisted;trigger.object_id="trigger";trigger.name="Trigger";unlisted.object_id="unlisted";unlisted.name="Unlisted";
 SimNumber setpoint;setpoint.object_id="setpoint";setpoint.name="Setpoint";setpoint.traits={10,30,.5f};setpoint.state=20;
 App.switches={&relay,&hidden};App.buttons={&trigger,&unlisted};App.numbers={&setpoint};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;for(const char *id:{"relay","trigger","setpoint"})n.export_actuator(id);n.init_auto(&nr,key);assert(!n.is_failed()&&n.catalog().fields.size()==3);
 step(g,n,gr,nr,25000,key);assert(g.radio_associated()&&n.associated());auto &fields=g.state().sensors;
 assert(fields[0].id=="relay"&&fields[0].kind==EntityKind::Switch&&fields[1].kind==EntityKind::Number&&fields[2].kind==EntityKind::Button);
 p::Bytes b;p::fixed_field(b,1,p::entity_key("relay"));p::uint_field(b,2,1);g.queue_command({33,b});step(g,n,gr,nr,8000,key);assert(relay.state==1&&relay.calls==1&&fields[0].value==1);
 b.clear();p::fixed_field(b,1,p::entity_key("setpoint"));p::float_field(b,2,22.5f);g.queue_command({51,b});step(g,n,gr,nr,8000,key);assert(setpoint.calls==1&&setpoint.state==22.5f&&fields[1].value==22.5f);
 b.clear();p::fixed_field(b,1,p::entity_key("setpoint"));p::float_field(b,2,22.6f);g.queue_command({51,b});step(g,n,gr,nr,1000,key);assert(setpoint.calls==1&&g.state().command_status=="Invalid actuator command");
 b.clear();p::fixed_field(b,1,p::entity_key("trigger"));drop_receipts=1;g.queue_command({62,b});step(g,n,gr,nr,8000,key);assert(trigger.calls==1&&g.state().command_status.find("Accepted")==0);n.receive_packet(last_command,-91,10);step(g,n,gr,nr,2000,key);assert(trigger.calls==1);
 b.clear();p::fixed_field(b,1,p::entity_key("unlisted"));g.queue_command({62,b});step(g,n,gr,nr,2000,key);assert(unlisted.calls==0);
 Node bad;bad.set_auto_discovery(true);bad.export_actuator("internal_switch");assert(!bad.prepare());
 App.switches.clear();App.buttons.clear();App.numbers.clear();air.clear();std::cout<<"PASS: native switch/number states, actuator dispatch, invalid step, dropped receipt and duplicate button command, explicit export allowlist\n";
}
static void test_extended_catalog(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 std::array<sensor::Sensor,31> sensors;SimSwitch relay;relay.object_id="zz_relay";relay.name="Test relay";relay.category=1;relay.icon="mdi:toggle-switch";
 for(unsigned i=0;i<sensors.size();++i){auto &e=sensors[i];e.object_id="s"+std::to_string(i);e.name="Meter "+std::to_string(i);e.unit="kWh";e.state=float(i);e.state_class=2;e.category=2;e.icon="mdi:flash";App.sensors.push_back(&e);}
 App.switches={&relay};sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.set_extended_catalog(true);n.export_actuator("zz_relay");n.init_auto(&nr,key);assert(!n.is_failed()&&n.catalog().fields.size()==32);
 Bytes descriptor;assert(encode_modern(n.catalog(),descriptor)&&descriptor.size()>7*CHUNK&&descriptor.size()<=MAX_DESCRIPTOR);
 step(g,n,gr,nr,45000,key);assert(g.radio_associated()&&n.associated());auto &fields=g.state().sensors;
 assert(fields.size()==36&&fields[0].state_class==2&&fields[0].category==2&&fields[0].icon=="mdi:flash"&&fields[31].id=="zz_relay"&&fields[31].category==1);
 p::Bytes b;p::fixed_field(b,1,p::entity_key("zz_relay"));p::uint_field(b,2,1);g.queue_command({33,b});step(g,n,gr,nr,8000,key);assert(relay.state==1&&relay.calls==1&&fields[31].value==1);
 sensors[0].state=100;n.force_snapshot();step(g,n,gr,nr,6000,key);assert(fields[0].value==100);
 Node legacy;legacy.set_auto_discovery(true);assert(!legacy.prepare());
 App.sensors.resize(1);assert(legacy.prepare());assert(!legacy.catalog().extended);
 // Boot directly on a slow operational PHY and lose one fragment during the
 // first large descriptor. A complete retry must still associate the node.
 App.sensors.clear();for(auto &sensor:sensors)App.sensors.push_back(&sensor);
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;const Phy slow{868300,125,10,8,32};assert(slow.valid()&&7*(phy_airtime_ms(194,slow)+2000)>30000u);
 nvs_values["lap_channel/preferred"]=phy_code(slow);sx126x::SX126x gr2,nr2;Gateway g2;g2.set_policy(14,3600000,2);g2.init(&gr2,key,2);g2.set_discovery(true,true,"home");Node n2;n2.set_extended_catalog(true);n2.export_actuator("zz_relay");n2.init_auto(&nr2,key);n2.set_policy(14,3600000,10,22,2);drop_extended_part_once=true;
 step(g2,n2,gr2,nr2,210000,key);assert(!drop_extended_part_once&&g2.active_phy()==slow&&g2.radio_associated()&&n2.associated()&&g2.state().sensors.size()==36);
 // No partial transmission if the complete large descriptor cannot fit.
 n2.limit_telemetry_remaining(5000);const auto sent=descriptor_count;const auto sequence=n2.sequence();
 // force the full descriptor cadence, without mutating its content.
 n2.force_descriptor();step(g2,n2,gr2,nr2,5000,key);assert(n2.sequence()==sequence+1&&descriptor_count==sent);
 App.sensors.clear();App.switches.clear();air.clear();std::cout<<"PASS: 32-entity extended descriptor over eight fragments, metadata, compact state, authenticated actuator at index 31, slow PHY/lost fragment recovery, airtime deferral and legacy catalog bounds\n";
}
static void test_event_updates(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 sensor::Sensor ordinary,selected;ordinary.object_id="ordinary";ordinary.name="Ordinary";ordinary.state=20;selected.object_id="selected";selected.name="Selected";selected.state=20;selected.decimals=1;
 binary_sensor::BinarySensor door;door.object_id="door";door.name="Door";
 text_sensor::TextSensor msg;msg.object_id="message";msg.name="Message";msg.state="Ready";
 SimSwitch relay;relay.object_id="relay";relay.name="Relay";relay.valid=true;
 SimNumber number;number.object_id="setpoint";number.name="Setpoint";number.traits={10,30,.5f};number.state=20;
 App.sensors={&ordinary,&selected};App.binary_sensors={&door};App.text_sensors={&msg};App.switches={&relay};App.numbers={&number};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.export_actuator("relay");n.export_actuator("setpoint");n.add_event_entity("selected");n.add_event_entity("message");n.init_auto(&nr,key);assert(!n.is_failed());
 step(g,n,gr,nr,25000,key);assert(n.associated());auto &v=g.state().sensors;assert(v.size()==10);assert(v[0].id=="door"&&v[1].id=="message"&&v[2].id=="ordinary"&&v[3].id=="relay"&&v[4].id=="selected"&&v[5].id=="setpoint");
 auto seq=n.sequence();ordinary.state=22;selected.state=20.01f;step(g,n,gr,nr,12000,key);assert(n.sequence()==seq);
 door.state=true;step(g,n,gr,nr,4000,key);assert(n.sequence()==seq+1&&v[0].value==1&&v[2].value==22);
 seq=n.sequence();relay.state=true;number.state=21.5f;msg.state="Changed";selected.state=20.2f;
 step(g,n,gr,nr,2000,key);assert(n.sequence()==seq);step(g,n,gr,nr,12000,key);assert(n.sequence()==seq+1&&v[1].text=="Changed"&&v[3].value==1&&v[4].value==20.2f&&v[5].value==21.5f);
 seq=n.sequence();selected.state=20.4f;step(g,n,gr,nr,14000,key);assert(n.sequence()==seq+1&&v[4].value==20.4f);
 seq=n.sequence();msg.state="Text only";step(g,n,gr,nr,14000,key);assert(n.sequence()==seq+1&&v[1].text=="Text only");
 seq=n.sequence();door.valid=false;step(g,n,gr,nr,14000,key);assert(n.sequence()==seq+1&&!v[0].valid());
 seq=n.sequence();step(g,n,gr,nr,12000,key);assert(n.sequence()==seq);
 n.set_event_updates(false,10);door.valid=true;door.state=false;step(g,n,gr,nr,12000,key);assert(n.sequence()==seq&&!v[0].valid());
 n.force_snapshot();step(g,n,gr,nr,5000,key);assert(v[0].valid()&&v[0].value==0);
 n.set_event_updates(true,10);seq=n.sequence();n.deny_airtime();door.state=true;step(g,n,gr,nr,16000,key);assert(n.sequence()==seq+1&&v[0].value==0);step(g,n,gr,nr,16000,key);assert(n.sequence()==seq+1); // budget denial must not cause event retry storms
 Node bad;bad.set_auto_discovery(true);bad.add_event_entity("not_exported");assert(!bad.prepare());
 App.sensors.clear();App.binary_sensors.clear();App.text_sensors.clear();App.switches.clear();App.numbers.clear();air.clear();std::cout<<"PASS: event snapshots, coalescing, rate limit, numeric opt-in and precision, text opt-in, invalid states, disable, airtime deferral and unknown ID rejection\n";
}
static void test_delta_updates(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 std::array<sensor::Sensor,12> sensors;for(unsigned i=0;i<sensors.size();++i){auto &e=sensors[i];e.object_id="s"+std::to_string(i);e.name=e.object_id;e.state=float(i);App.sensors.push_back(&e);}
 binary_sensor::BinarySensor door;door.object_id="door";door.name="Door";App.binary_sensors={&door};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.set_extended_catalog(true);n.init_auto(&nr,key);assert(!n.is_failed());
 step(g,n,gr,nr,25000,key);assert(n.associated());auto &fields=g.state().sensors;assert(fields.size()==17&&fields[0].id=="door");
 auto d=delta_frames;auto seq=n.sequence();const auto deadline=n.periodic_due();door.state=true;step(g,n,gr,nr,6000,key);assert(delta_frames==d+1&&n.sequence()==seq+1&&fields[0].value==1&&fields[1].value==0&&n.periodic_due()==deadline);
 d=delta_frames;drop_delta_ack=1;door.state=false;sensors[0].state=77;step(g,n,gr,nr,27000,key);assert(!drop_delta_ack&&delta_frames>=d+1&&fields[0].value==0&&fields[1].value==77);
 d=delta_frames;door.state=true;step(g,n,gr,nr,14000,key);assert(delta_frames==d+1&&fields[0].value==1&&fields[1].value==77&&n.periodic_due()==deadline);
 // A real scheduled all-state refresh follows even after early updates.
 auto periodic=compact_frames;step(g,n,gr,nr,deadline-clock_ms+6000,key);assert(compact_frames==periodic+1);
 auto full=compact_frames;n.force_snapshot();step(g,n,gr,nr,6000,key);assert(compact_frames==full+1);
 n.set_delta_updates(false);d=delta_frames;full=compact_frames;door.state=false;step(g,n,gr,nr,16000,key);assert(delta_frames==d&&compact_frames==full+1&&fields[0].value==0);
 n.set_delta_updates(true);g.clear_baseline();door.state=true;d=delta_frames;step(g,n,gr,nr,12000,key);assert(delta_frames>d&&g.state().sensors[0].value==0);
 step(g,n,gr,nr,120000,key);assert(n.associated()&&g.radio_associated()&&g.state().sensors[0].value==1);
 App.sensors.clear();App.binary_sensors.clear();air.clear();std::cout<<"PASS: associated delta chain, lost ACK, unchanged state preservation, periodic full refresh, compatibility switch and orphan delta rejection/reassociation\n";
}
class SimSelect:public select::Select {public:unsigned calls=0;void control(size_t v)override{assert(v<options.size());publish_state(v);++calls;}};
static void test_select_thresholds(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 SimSelect mode;mode.object_id="mode";mode.name="Mode";mode.options={"Off","Eco","Boost"};mode.publish_state(size_t(0));App.selects={&mode};
 sensor::Sensor battery,lat,lon;battery.object_id="battery";battery.name="Battery";battery.state=10;lat.object_id="latitude";lat.name="Latitude";lat.state=41;lon.object_id="longitude";lon.name="Longitude";lon.state=12;App.sensors={&battery,&lat,&lon};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.set_extended_catalog(true);n.export_actuator("mode");n.add_event_threshold("battery",.5);n.set_gps_min_distance(10);n.init_auto(&nr,key);assert(!n.is_failed());
 step(g,n,gr,nr,25000,key);assert(n.associated());auto &fields=g.state().sensors;assert(fields[3].kind==EntityKind::Select&&fields[3].options==mode.options&&fields[3].value==0);
 auto seq=n.sequence();battery.state=10.2f;lat.state=41.00001f;step(g,n,gr,nr,12000,key);assert(n.sequence()==seq);
 battery.state=10.6f;step(g,n,gr,nr,6000,key);assert(n.sequence()==seq+1&&fields[0].value==10.6f);seq=n.sequence();
 lat.state=41.0002f;step(g,n,gr,nr,14000,key);assert(n.sequence()==seq+1&&fields[1].value==lat.state);
 p::Bytes b;p::fixed_field(b,1,p::entity_key("mode"));p::str_field(b,2,"Boost");drop_receipts=1;g.queue_command({54,b});step(g,n,gr,nr,15000,key);assert(mode.calls==1&&mode.published==2&&fields[3].value==2);
 b.clear();p::fixed_field(b,1,p::entity_key("mode"));p::str_field(b,2,"Invalid");g.queue_command({54,b});step(g,n,gr,nr,1000,key);assert(mode.calls==1&&g.state().command_status=="Invalid actuator command");
 mode.publish_state(1);step(g,n,gr,nr,15000,key);assert(fields[3].value==1);mode.options={"Boost","Eco","Off"};b.clear();p::fixed_field(b,1,p::entity_key("mode"));p::str_field(b,2,"Off");g.queue_command({54,b});step(g,n,gr,nr,15000,key);assert(mode.calls==1);
 Node bad;bad.set_auto_discovery(true);bad.export_actuator("mode");assert(!bad.prepare());
 App.selects.clear();App.sensors.clear();air.clear();std::cout<<"PASS: native Select control, lost receipt, local change, invalid option, changed option list rejection, numeric/GPS event thresholds\n";
}
static void test_light(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 light::LightState lamp;lamp.object_id="lamp";lamp.name="Lamp";App.lights={&lamp};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.set_extended_catalog(true);n.export_actuator("lamp");n.init_auto(&nr,key);assert(!n.is_failed());
 step(g,n,gr,nr,25000,key);assert(n.associated());auto &e=g.state().sensors[0];assert(e.kind==EntityKind::Light&&e.light_modes==std::vector<uint8_t>{35}&&e.value==0);
 p::Bytes b;p::fixed_field(b,1,p::entity_key("lamp"));p::uint_field(b,2,1);p::uint_field(b,3,1);p::uint_field(b,4,1);p::float_field(b,5,.5);p::uint_field(b,6,1);p::float_field(b,7,1);p::float_field(b,8,.25);p::uint_field(b,14,1);p::uint_field(b,15,2000);drop_receipts=1;g.queue_command({32,b});step(g,n,gr,nr,15000,key);
 assert(lamp.calls==1&&lamp.remote_values.on&&lamp.remote_values.brightness==.5f&&lamp.remote_values.g==.25f&&lamp.remote_values.b==0&&lamp.transition==2000);assert(e.light_state[2]==128&&e.light_state[5]==64&&e.value==1);
 lamp.remote_values.brightness=.8f;step(g,n,gr,nr,15000,key);assert(e.light_state[2]==204);
 b.clear();p::fixed_field(b,1,p::entity_key("lamp"));p::uint_field(b,12,1);p::float_field(b,13,300);g.queue_command({32,b});step(g,n,gr,nr,1000,key);assert(lamp.calls==1&&g.state().command_status=="Invalid actuator command");
 App.lights.clear();air.clear();std::cout<<"PASS: native Light descriptor, atomic RGB brightness transition, lost receipt, local event, unsupported CT rejection\n";
}
static void test_cover(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};drop_receipts=0;drop_all_receipts=false;
 cover::Cover blind;blind.object_id="blind";blind.name="Blind";App.covers={&blind};
 sx126x::SX126x gr,nr;Gateway g;g.init(&gr,key,1);g.set_discovery(true,true,"home");Node n;n.set_extended_catalog(true);n.export_actuator("blind");n.init_auto(&nr,key);assert(!n.is_failed());
 step(g,n,gr,nr,25000,key);assert(n.associated());auto &e=g.state().sensors[0];assert(e.kind==EntityKind::Cover&&e.cover_traits==62&&e.value==pack24(0,100,0));
 auto movement=[](float pos){p::Bytes b;p::fixed_field(b,1,p::entity_key("blind"));p::uint_field(b,4,1);p::float_field(b,5,pos);return p::Message{30,b};};
 drop_receipts=1;g.queue_command(movement(.65f));step(g,n,gr,nr,15000,key);assert(blind.calls==1&&blind.position==.65f&&e.value==pack24(65,100,1));
 blind.current_operation=cover::COVER_OPERATION_IDLE;step(g,n,gr,nr,15000,key);assert(e.value==pack24(65,100,0));
 p::Bytes stop;p::fixed_field(stop,1,p::entity_key("blind"));p::uint_field(stop,8,1);g.queue_command(movement(.1f));g.queue_command(movement(.9f));g.queue_command({30,stop});step(g,n,gr,nr,15000,key);assert(blind.calls==2&&blind.stops==1&&blind.position==.65f);
 blind.traits.pos=false;g.queue_command(movement(.2f));step(g,n,gr,nr,15000,key);assert(blind.calls==2);
 App.covers.clear();air.clear();std::cout<<"PASS: Cover control, lost receipt, local motion state, STOP cancels queued movement, changed traits rejected\n";
}
static void test_wide_phy(const Key &key){
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;device_namespace.clear();fake_mac={1,2,3,4,5,6};
 sensor::Sensor temp;temp.state=20;sx126x::SX126x gr,nr;Gateway g;Node n;g.set_policy(14,3600000,2);g.add_lab_channel(868300);g.add_lab_channel(865000);g.init(&gr,key,1);g.set_discovery(true,true,"home");n.add_lab_channel(868300);n.add_lab_channel(865000);n.init(&nr,key,&temp,true,"home","tracker",true);n.set_policy(14,3600000,10,22,2);
 step(g,n,gr,nr,25000,key);assert(g.radio_associated());
 const Phy narrow{865000,62.5f,8,6,12};const Phy slow{868300,500,12,5,8};
 for(const auto &target:{narrow,slow}){assert(g.request_profile(target));step(g,n,gr,nr,45000,key);assert(!g.migrating()&&g.active_phy()==target&&radio_phy(nr)==target&&g.radio_associated());assert(nvs_values["lap_channel/preferred"]==phy_code(target));}
 assert(!g.request_profile({868300,125,12,8,32}));assert(g.request_profile(Phy{}));step(g,n,gr,nr,45000,key);assert(!g.migrating()&&g.active_phy()==Phy{}&&radio_phy(nr)==Phy{});
 air.clear();std::cout<<"PASS: extended narrow bandwidth/SF12 wide-band migrations, persisted codes, excessive airtime rejected and bootstrap restored\n";
}
int main(){
 Key key{};key.fill(42);sx126x::SX126x gr,nr;sensor::Sensor sensor;sensor.state=3.8f;Gateway g;Node n;g.init(&gr,key,1);n.init(&nr,key,&sensor);
 step(g,n,gr,nr,18000,key);assert(g.state().online&&g.state().immediate&&g.state().max_power==14&&g.state().power.value==10);
 const auto telemetry_before=descriptor_count;
 #if LAP_NATIVE_ASYNC
 gr.reject_once=true; // BUSY admission must not count as an in-flight command.
#endif
 g.power(12);step(g,n,gr,nr,1000,key);assert(n.power()==12&&nr.power==12&&g.state().power.value==12&&g.state().command_status.find("Confirmed")==0&&descriptor_count==telemetry_before);
#if LAP_NATIVE_ASYNC
 // Simulate a radio RX in progress, then a physical TX completion failure.
 gr.receiving=true;const auto before_busy=command_tx;g.ping();step(g,n,gr,nr,300,key);assert(command_tx==before_busy);
 gr.receiving=false;gr.fail_once=true;step(g,n,gr,nr,4000,key);assert(command_tx==before_busy+1&&g.state().command_status.find("2 attempts")!=std::string::npos);
#endif
 // Loss of first receipt must retry identical ciphertext and execute the power setting only once.
 const auto writes=settings_writes;const auto tx=command_tx;drop_receipts=1;g.power(8);step(g,n,gr,nr,5000,key);
 assert(n.power()==8&&g.state().power.value==8&&settings_writes==writes+1&&command_tx==tx+2&&g.state().command_status.find("2 attempts")!=std::string::npos);
 const auto stale=last_command;
 g.ping();step(g,n,gr,nr,1000,key);assert(g.state().command_rtt.valid()&&g.state().command_rtt.value>0);
 g.power(9);g.interval(120);g.power(10);step(g,n,gr,nr,4000,key);assert(n.power()==10&&n.interval()==120&&g.state().power.value==10&&g.state().interval.value==120);
 // Queue a disallowed power: rejected locally by the gateway without a radio transmission.
 const auto before=command_tx;g.power(15);step(g,n,gr,nr,1000,key);assert(command_tx==before&&n.power()==10);
 // Force an erroneous gateway ceiling; the node must still enforce its own policy.
 g.state().max_power=22;g.power(15);step(g,n,gr,nr,1000,key);assert(n.power()==10&&g.state().max_power==14&&g.state().command_status.find("Rejected")==0);
 // No receipt after any retry is an uncertain outcome, not a confirmed setting.
 drop_all_receipts=true;const auto before_lost=settings_writes;g.power(11);step(g,n,gr,nr,10000,key);
 assert(n.power()==11&&g.state().power.value==10&&settings_writes==before_lost+1&&g.state().command_status=="Command unconfirmed");
 drop_all_receipts=false;n.force_snapshot();step(g,n,gr,nr,4000,key);assert(g.state().power.value==11);
 g.power(10);step(g,n,gr,nr,1000,key);assert(g.state().power.value==10);
 // The fifth queued command is rejected instead of overwriting one of the first four.
 g.power(8);g.power(9);g.power(11);g.power(10);g.power(14);assert(g.state().command_status=="Command queue full");
 step(g,n,gr,nr,5000,key);assert(n.power()==10&&g.state().power.value==10);
 // A snapshot requested by command no longer waits for the normal telemetry interval.
 g.snapshot();step(g,n,gr,nr,4000,key);assert(descriptor_count>telemetry_before);
 // A restarted gateway has lost the descriptor and must recover via a full snapshot.
 Gateway fresh;fresh.init(&gr,key,2);assert(!first_full_snapshot.empty());fresh.receive_packet(first_full_snapshot,-80,10);assert(!fresh.state().online);n.force_snapshot();step(fresh,n,gr,nr,50000,key);assert(fresh.state().immediate&&fresh.state().power.value==10);
 const auto before_replay=settings_writes;n.receive_packet(stale,-90,10);step(fresh,n,gr,nr,1000,key);assert(settings_writes==before_replay&&n.power()==10);
 // Reboot the node: durable epoch changes; settings survive; earlier-epoch commands are rejected.
 Node rebooted;rebooted.init(&nr,key,&sensor);assert(rebooted.power()==10&&rebooted.interval()==120);
 rebooted.receive_packet(stale,-90,10);step(fresh,rebooted,gr,nr,18000,key);assert(settings_writes==before_replay&&fresh.state().immediate);
 fresh.deny_airtime();const auto before_budget=command_tx;fresh.ping();step(fresh,rebooted,gr,nr,1000,key);assert(command_tx==before_budget&&fresh.state().command_status=="Duty budget exhausted");
 // Durable budget reserves before TX and carries debt through a reboot, even without RTC.
 DurableAirtimeBudget budget;budget.limit_ms=1000;assert(budget.restore("test_air",10));assert(budget.reserve(10,194));
 DurableAirtimeBudget reboot_budget;reboot_budget.limit_ms=1000;assert(reboot_budget.restore("test_air",20));assert(!reboot_budget.reserve(20,194));assert(reboot_budget.reserve(3604020,194));
 DurableAirtimeBudget broken;assert(broken.restore("test_fail",0));fail_nvs_writes=true;assert(!broken.reserve(0,194));fail_nvs_writes=false;assert(broken.reserve(0,194));
 DurableAirtimeBudget idle;assert(idle.restore("idle_air",0));assert(idle.reserve(0,194));const auto debt=nvs_values.at("idle_air/airtime");assert(debt>0);
 idle.refresh(3603999);assert(nvs_values.at("idle_air/airtime")==debt);
 fail_nvs_writes=true;idle.refresh(3664000);assert(idle.remaining(3664000)==36000&&nvs_values.at("idle_air/airtime")==debt);
 fail_nvs_writes=false;idle.refresh(3724000);assert(nvs_values.at("idle_air/airtime")==0);
 DurableAirtimeBudget idle_reboot;assert(idle_reboot.restore("idle_air",0)&&idle_reboot.used==0);
 std::cout<<"PASS: expired idle airtime checkpoint; failed write retains safe debt; reboot after expiry\n";
 SnapshotWatermark watermark;assert(watermark.restore());Header latest{fake_mac,99,1,0,1};fail_nvs_writes=true;assert(!watermark.commit(latest));fail_nvs_writes=false;assert(watermark.commit(latest));SnapshotWatermark restored;assert(restored.restore()&&!restored.allows(latest));latest.seq++;assert(restored.allows(latest));
 // Laboratory override preserves durable accounting and normal enforcement.
 DurableAirtimeBudget lab_budget;lab_budget.allow_lab_override(true);lab_budget.limit_ms=1000;assert(lab_budget.restore("lab_air",0));
 while(lab_budget.reserve(0,194,true)){} assert(lab_budget.used<=900);
 assert(lab_budget.reserve(0,54));while(lab_budget.reserve(0,54)){} assert(lab_budget.used<=1000);
 assert(lab_budget.wait_ms(0,194)>0&&lab_budget.set_override(true,0));
 for(unsigned i=0;i<20;++i)assert(lab_budget.reserve(1,194));
 assert(lab_budget.used>1000&&nvs_values.at("lab_air/airtime")>=lab_budget.used);
 assert(lab_budget.set_override(false,2)&&!lab_budget.reserve(2,54));
 assert(lab_budget.set_override(true,3)&&lab_budget.override_active(1800002)&&!lab_budget.override_active(1800003));
 DurableAirtimeBudget lab_reboot;lab_reboot.allow_lab_override(true);lab_reboot.limit_ms=1000;assert(lab_reboot.restore("lab_air",4)&&!lab_reboot.override_active(4)&&lab_reboot.used>=lab_budget.used&&!lab_reboot.reserve(4,54));
 assert(lab_reboot.set_override(true,4));fail_nvs_writes=true;assert(!lab_reboot.reserve(4,194));fail_nvs_writes=false;
 std::cout<<"PASS: control reserve, override expiry/default-off, persistent full accounting and fail-closed storage\n";
 // Independent association tests use clean simulated NVS (fresh deployment).
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;drop_all_receipts=false;
 sx126x::SX126x gr2,nr2;Gateway paired;Node joining;paired.init(&gr2,key,1);paired.set_discovery(true,true,"home");
 paired.receive_packet(first_full_snapshot,-90,10);assert(!paired.state().online);
 joining.init(&nr2,key,&sensor,true);step(paired,joining,gr2,nr2,8000,key);
 assert(paired.radio_associated()&&paired.state().immediate&&join_requests==1&&join_offers==1&&join_confirms==1);
 assert(paired.session().data!=paired.session().up&&paired.session().up!=paired.session().down);
 paired.power(12);step(paired,joining,gr2,nr2,1000,key);assert(joining.power()==12&&paired.state().power.value==12);
 const auto prior_command=last_command;const auto first_session=paired.session().data;
 // Strict association refuses legacy data even when the group key is known.
 assert(!first_full_snapshot.empty());paired.receive_packet(first_full_snapshot,-90,10);assert(paired.radio_associated());
 // Reboot gateway; old confirmation and associated data must not enroll a node.
 Gateway restarted;restarted.init(&gr2,key,2);restarted.set_discovery(true,true,"home");
 restarted.receive_packet(old_request,-90,10);restarted.receive_packet(old_confirm,-90,10);restarted.receive_packet(associated_snapshot,-90,10);assert(!restarted.session().valid&&!restarted.state().online);
 joining.force_snapshot();step(restarted,joining,gr2,nr2,55000,key);
 assert(restarted.radio_associated()&&restarted.state().immediate&&restarted.session().data!=first_session);
 auto writes_before=settings_writes;joining.receive_packet(prior_command,-90,10);joining.receive_packet(old_offer,-90,10);step(restarted,joining,gr2,nr2,1000,key);assert(settings_writes==writes_before&&joining.power()==12);
 // Actual migration over a simulated frequency-selective link. No packet is
 // delivered when the radios are tuned to different channels.
 assert(restarted.request_channel(869525));step(restarted,joining,gr2,nr2,12000,key);
 assert(restarted.active_channel()==869525&&nr2.frequency==869525000&&gr2.frequency==869525000&&!restarted.migrating()&&restarted.migration_status()=="Operating channel verified by all members");
 restarted.ping();step(restarted,joining,gr2,nr2,2000,key);assert(restarted.state().command_status.find("Confirmed")==0);
 assert(!restarted.request_channel(869000));assert(restarted.request_channel(BOOTSTRAP_KHZ));step(restarted,joining,gr2,nr2,12000,key);
 assert(restarted.active_channel()==BOOTSTRAP_KHZ&&nr2.frequency==868300000&&!restarted.migrating());
 // Lose the retune command receipt: only the node changes frequency; both must
 // return to bootstrap and renew their session without a manual intervention.
 lose_commit_receipt=true;assert(restarted.request_channel(868500));step(restarted,joining,gr2,nr2,200000,key);lose_commit_receipt=false;
 assert(restarted.active_channel()==BOOTSTRAP_KHZ&&nr2.frequency==868300000&&restarted.radio_associated()&&!restarted.migrating());
 // Persist only after the new channel is actually verified. A rebooted node
 // starts at bootstrap and can find the live gateway in its periodic window.
 drop_snapshot_frequency=868450000;assert(restarted.request_channel(868450));step(restarted,joining,gr2,nr2,200000,key);drop_snapshot_frequency=0;
 assert(restarted.active_channel()==BOOTSTRAP_KHZ&&nr2.frequency==868300000&&restarted.radio_associated()&&restarted.preferred_channel()==BOOTSTRAP_KHZ);
 joining.set_channel_mask(BOOTSTRAP_ONLY);assert(restarted.request_channel(869525));step(restarted,joining,gr2,nr2,5000,key);
 assert(restarted.active_channel()==BOOTSTRAP_KHZ&&restarted.migration_status().find("Migration aborted before commit")==0);
 joining.set_channel_mask(ALL_CHANNELS);assert(restarted.request_channel(869525));step(restarted,joining,gr2,nr2,12000,key);
 assert(restarted.preferred_channel()==869525&&restarted.active_channel()==869525);
 nr2.frequency=868300000;Node channel_reboot;channel_reboot.init(&nr2,key,&sensor,true);
 step(restarted,channel_reboot,gr2,nr2,180000,key);
 assert(restarted.radio_associated()&&restarted.active_channel()==869525&&nr2.frequency==869525000&&!restarted.migrating());
 // The gateway restores the durable committed frequency after reboot.
 gr2.frequency=868300000;Gateway channel_gateway;channel_gateway.init(&gr2,key,3);channel_gateway.set_discovery(true,true,"home");
 assert(channel_gateway.preferred_channel()==869525&&channel_gateway.active_channel()==869525);
 channel_reboot.force_snapshot();step(channel_gateway,channel_reboot,gr2,nr2,150000,key);
 assert(channel_gateway.radio_associated()&&channel_gateway.active_channel()==869525&&nr2.frequency==869525000&&!channel_gateway.migrating());
 std::cout<<"PASS: frequency migration on matched channel, command on new channel, return to bootstrap, lost migration receipt and lost new-channel verification receipt recovery, local channel rejection, node reboot in rendezvous windows, gateway reboot and saved preference restoration\n";
 // Reproduce the field failure: all new-channel ACKs disappear while the
 // gateway receives uplinks. Both peers recover and the actual Select rolls back.
 assert(channel_gateway.request_channel(BOOTSTRAP_KHZ));step(channel_gateway,channel_reboot,gr2,nr2,12000,key);
 lora_radio_ctrl::LoraRadio manager;lora_radio_ctrl::ProfileChannel picker(&manager);
 lora_radio_ctrl::ProfileMember member_picker(&manager);
 manager.set_radio(&gr2);manager.set_gateway(&channel_gateway);manager.set_channel_select(&picker);
 text_sensor::TextSensor membership_action;manager.set_member_action_sensor(&membership_action);
 manager.set_member_select(&member_picker);manager.setup();assert(picker.published==4&&member_picker.published==0&&membership_action.published=="Idle - No membership action");
 const auto member_identity=channel_gateway.member_identity(0);assert(!member_identity.empty());
 manager.choose_member(1);assert(member_picker.published==1);
 manager.press(4); // Online member must not be removed; selection returns to None.
 assert(member_picker.published==0&&channel_gateway.member_identity(0)==member_identity);
 std::cout<<"PASS: native Select overload compatibility, startup index zero and member selection reset\n";
 const auto no_op_tx=command_tx;
 const auto no_op_nvs=nvs_values;
 manager.choose_channel(9);manager.control(1,250); // Illegal occupied bandwidth at 869.525 MHz.
 assert(!channel_gateway.migrating()&&manager.status()=="Invalid PHY: nominal band, preamble or 3.5 s frame limit");
 manager.press(5);assert(!channel_gateway.migrating()&&picker.published==9&&manager.desired_bandwidth()==250);
 assert(command_tx==no_op_tx&&nvs_values==no_op_nvs);
 manager.choose_channel(4);manager.control(1,125);manager.press(5);
 assert(!channel_gateway.migrating()&&command_tx==no_op_tx&&nvs_values==no_op_nvs);
 std::cout<<"PASS: invalid combined draft remains editable; unchanged profile Apply causes no TX or NVS write\n";
 const auto rearm_before=nr2.configurations;
 // Stage changes without RF traffic. Apply submits the complete proposal.
 manager.choose_channel(4);assert(!channel_gateway.migrating()&&picker.published==4);
 drop_ack_frequency=869525000;manager.choose_channel(9);
 assert(!channel_gateway.migrating()&&picker.published==9&&channel_gateway.active_channel()==BOOTSTRAP_KHZ);
 manager.press(5);assert(channel_gateway.migrating());
 manager.choose_channel(8);assert(channel_gateway.migrating()&&picker.published==9);
 step(channel_gateway,channel_reboot,gr2,nr2,200000,key);manager.loop();drop_ack_frequency=0;
 assert(channel_gateway.radio_associated()&&channel_gateway.active_channel()==BOOTSTRAP_KHZ&&picker.published==4);
 assert(nr2.configurations>=rearm_before+3); // retune, trial RX re-arm, recovery
 // A valid selection is staged until explicit Apply.
 manager.choose_channel(8);assert(!channel_gateway.migrating()&&picker.published==8);manager.press(5);assert(channel_gateway.migrating());
 step(channel_gateway,channel_reboot,gr2,nr2,12000,key);manager.loop();
 assert(!channel_gateway.migrating()&&channel_gateway.active_channel()==868500&&picker.published==8);
 manager.choose_channel(4);manager.press(5);step(channel_gateway,channel_reboot,gr2,nr2,12000,key);manager.loop();
 assert(channel_gateway.active_channel()==BOOTSTRAP_KHZ&&picker.published==4);
 // Rejection by the peer also restores the Select, rather than leaving a
 // proposed channel that was never made active.
 channel_reboot.set_channel_mask(BOOTSTRAP_ONLY);
 manager.choose_channel(8);manager.press(5);step(channel_gateway,channel_reboot,gr2,nr2,5000,key);manager.loop();
 assert(!channel_gateway.migrating()&&channel_gateway.active_channel()==BOOTSTRAP_KHZ&&picker.published==4);
 std::cout<<"PASS: staged Select and explicit Apply, no-op selection, busy guard, success and node rejection rollback\n";
 channel_reboot.set_channel_mask(ALL_CHANNELS);
 std::cout<<"PASS: new-channel downlink loss reproduced (VERIFY lost); RX re-arm, automatic recovery and selector rollback\n";
 // SCAN mode never opens discovery windows. A cold client sweeps only the local
 // allowlist, including a non-bootstrap channel selected before gateway reboot.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 nvs_values["lap_channel/preferred"]=869525;
 sx126x::SX126x sgr,snr;Gateway scan_gw;Node scan_node;
 scan_gw.set_scan_discovery(true);scan_gw.init(&sgr,key,1);scan_gw.set_discovery(true,true,"home");
 scan_node.set_scan_discovery(true);scan_node.init(&snr,key,&sensor,true);
 expect_gateway_frequency=869525000;step(scan_gw,scan_node,sgr,snr,100000,key);expect_gateway_frequency=0;
 assert(scan_gw.radio_associated()&&scan_gw.state().immediate&&snr.frequency==869525000);
 assert(!scan_gw.request_profile(Phy{869525,125,8,6,8})&&!scan_gw.migrating());
 scan_gw.ping();step(scan_gw,scan_node,sgr,snr,2000,key);assert(scan_gw.state().command_status.find("Confirmed")==0);
 assert(scan_gw.request_channel(868500));step(scan_gw,scan_node,sgr,snr,12000,key);
 assert(scan_gw.active_channel()==868500&&scan_gw.preferred_channel()==868500&&snr.frequency==868500000);
 drop_ack_frequency=868100000;assert(scan_gw.request_channel(868100));step(scan_gw,scan_node,sgr,snr,250000,key);drop_ack_frequency=0;
 assert(scan_gw.active_channel()==868500&&scan_gw.radio_associated()&&snr.frequency==868500000);
 // Reboot gateway on persisted operating frequency. Client recovers using scan.
 sgr.frequency=868300000;Gateway scan_reboot;scan_reboot.set_scan_discovery(true);scan_reboot.init(&sgr,key,2);scan_reboot.set_discovery(true,true,"home");
 scan_node.force_snapshot();expect_gateway_frequency=868500000;step(scan_reboot,scan_node,sgr,snr,120000,key);expect_gateway_frequency=0;
 assert(scan_reboot.radio_associated()&&scan_reboot.active_channel()==868500);
 // Mismatched mode must be rejected even when both share bootstrap frequency.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x mgr,mnr;Gateway mismatch;Node rendezvous_node;
 mismatch.set_scan_discovery(true);mismatch.init(&mgr,key,1);mismatch.set_discovery(true,true,"home");rendezvous_node.init(&mnr,key,&sensor,true);
 step(mismatch,rendezvous_node,mgr,mnr,40000,key);assert(!mismatch.radio_associated());
 std::cout<<"PASS: SCAN discovery on saved non-bootstrap channel without gateway windows; ping, migration, rollback to previous verified channel, restart and mode mismatch rejection\n";
 // Lost confirm forces a new discovery instead of silently falling back to v1.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x gr3,nr3;Gateway lost;Node recovering;lost.init(&gr3,key,1);lost.set_discovery(true,true,"home");
 drop_join_confirm=1;drop_join_offer=1;recovering.init(&nr3,key,&sensor,true);
 step(lost,recovering,gr3,nr3,100000,key);assert(lost.radio_associated()&&lost.state().immediate&&drop_join_confirm==0&&drop_join_offer==0);
 // Network ID mismatch must not publish the virtual device.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x gr4,nr4;Gateway other;Node wrong;other.init(&gr4,key,1);other.set_discovery(true,true,"home");wrong.init(&nr4,key,&sensor,true,"other");
 step(other,wrong,gr4,nr4,40000,key);assert(!other.session().valid&&!other.state().online);
 // Wrong group key and malformed/tampered packets cannot create an association.
 nvs_values.clear();nvs_blobs.clear();air.clear();clock_ms=0;
 sx126x::SX126x gr5,nr5;Gateway badkey;Node stranger;badkey.init(&gr5,key,1);badkey.set_discovery(true,true,"home");Key wrong_key{};wrong_key.fill(17);stranger.init(&nr5,wrong_key,&sensor,true);
 auto tampered=old_request;tampered.back()^=1;badkey.receive_packet(tampered,-90,10);step(badkey,stranger,gr5,nr5,40000,wrong_key);assert(!badkey.session().valid&&!badkey.state().online);
 JoinMessage j; j.network="home";auto encoded=encode_join(j);JoinMessage decoded;assert(decode_join(encoded,decoded));
 for(size_t i=0;i<encoded.size();++i){Bytes cut(encoded.begin(),encoded.begin()+i);assert(!decode_join(cut,decoded));}
 j.scan=true;j.profile.frequency=869525000;assert(decode_join(encode_join(j),decoded)&&decoded.scan&&decoded.profile.frequency==869525000);
 j.scan=false;assert(!decode_join(encode_join(j),decoded));
 j.profile.frequency=868300000;j.profile.sf=12;assert(!decode_join(encode_join(j),decoded));
 std::cout<<"PASS: authenticated discovery, per-session keys, strict admission, immediate command, gateway reboot, stale command/offer rejection, lost offer/confirm recovery, network/key mismatch, tampering and malformed profile\n";
 test_shared_survey(key);test_fast_monitor(key);test_site_survey(key);test_rf_bench(key);test_airtime_recovery(key);test_restart_admission(key);test_restart_hint(key,false);test_restart_hint(key,true);
 test_multi_restart_hint(key,false);test_multi_restart_hint(key,true);
 test_multi(key,false);test_multi(key,true);test_phy_migration(key);test_scan_profiles(key);
 test_transaction_restart(key,false,false);test_transaction_restart(key,false,true);test_transaction_restart(key,true,false);test_transaction_restart(key,true,true);
 test_auto_catalog(key);test_typed_catalog(key);test_lab_channels(key);test_actuators(key);test_extended_catalog(key);test_event_updates(key);test_delta_updates(key);test_select_thresholds(key);test_light(key);test_cover(key);test_wide_phy(key);
 std::cout<<"PASS: durable airtime across reboot, failed storage blocks TX, persisted snapshot replay rejection\n";
 std::cout<<"PASS: real gateway/node C++ over simulated radio: AES-GCM, standalone TX, lost receipt retry, single execution, FIFO, limits, ping, snapshot, restart recovery, replay rejection, airtime failure; async branch also tests BUSY/timeout; backend "<<RadioTx::mode()<<"\n";
}
