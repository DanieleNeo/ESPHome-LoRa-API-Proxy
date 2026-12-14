#include "esphome/components/lora_api_wire/delta.h"
#include "lora_api_gateway.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_mac.h>
#include "esphome/components/lora_api_wire/epoch.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <algorithm>
#include <cmath>
#include "esphome/components/lora_api_wire/channel_radio.h"

namespace esphome::lora_api_gateway {
using namespace protocol;
static const char *const TAG="lora_api_gateway";
constexpr size_t MAX_CLIENTS=16, MAX_RX=4096, MAX_TX=8192, MAX_FRAME=2048;
static bool nonblock(int fd) {int f=::fcntl(fd,F_GETFL,0);return f>=0&&::fcntl(fd,F_SETFL,f|O_NONBLOCK)==0;}
static bool retryable(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
// One non-blocking TCP/Noise session. The virtual ESPHome API terminates here, not on LoRa.
// Bound RX/TX buffers prevent a slow or malformed LAN client from growing memory indefinitely.
class Client {
 public:
  Client(int fd,unsigned index,uint32_t now):fd(fd),index(index),last_rx(now){}
  ~Client(){if(fd>=0)::close(fd);if(send_cipher)noise_cipherstate_free(send_cipher);if(recv_cipher)noise_cipherstate_free(recv_cipher);}
  int fd; unsigned index; bool dead=false; SessionState state; uint32_t last_rx;
  bool enqueue(const Bytes &b){if(tx.size()+b.size()>MAX_TX){dead=true;return false;}tx.insert(tx.end(),b.begin(),b.end());return true;}
  bool frame(const Bytes &b){return enqueue(envelope(b));}
  bool send_message(const Message &m){
    if(phase!=2||dead||m.data.size()>MAX_FRAME-20)return false;
    Bytes b=inner(m);size_t plain=b.size();b.resize(plain+16);
    NoiseBuffer nb;noise_buffer_init(nb);noise_buffer_set_inout(nb,b.data(),plain,b.size());
    if(noise_cipherstate_encrypt(send_cipher,&nb)!=0){dead=true;return false;}b.resize(nb.size);return frame(b);
  }
  void send_messages(const Messages &ms){for(const auto &m:ms)if(!send_message(m))break;}
  void reject(const char *reason){Bytes b{1};while(*reason)b.push_back(uint8_t(*reason++));frame(b);closing=true;}
  void pump(Node &n,noise::NoiseContext &ctx,uint32_t now,LoraApiGateway &gateway){

    if(dead||!n.online){dead=true;return;}
    if(uint32_t(now-last_rx)>(state.greeted?180000u:15000u)){dead=true;return;}
    if(!closing){
      uint8_t buf[512];auto got=::recv(fd,buf,sizeof(buf),0);
      if(got==0){dead=true;return;}if(got<0&&!retryable()){dead=true;return;}
      if(got>0){if(rx.size()+size_t(got)>MAX_RX){dead=true;return;}rx.insert(rx.end(),buf,buf+got);}
      for(unsigned count=0;count<8&&!dead&&!closing&&!rx.empty();count++){
        if(rx[0]!=1){if(phase==0&&rx[0]==0){reject("Encryption required");}else dead=true;break;}
        if(rx.size()<3)break;
        size_t len=get16(rx.data()+1);if(len>(phase==2?MAX_FRAME:128)){dead=true;break;}if(rx.size()<len+3)break;
        Bytes b(rx.begin()+3,rx.begin()+3+len);rx.erase(rx.begin(),rx.begin()+3+len);
        if(phase==0){
          auto p=prologue(b);if(handshake.init(ctx,p.data(),p.size())!=0){dead=true;break;}
          if(!frame(server_hello(n.name,n.compact_mac))) break;
          phase=1;
        }else if(phase==1){
          if(b.empty()||b[0]!=0||handshake.read_message(b.data()+1,b.size()-1)!=0){reject("Handshake MAC failure");break;}
          uint8_t out[65]{};size_t outlen=0;
          if(handshake.action()!=noise::NoiseResponderHandshake::Action::ACTION_WRITE||handshake.write_message(out+1,64,outlen)!=0||handshake.split(send_cipher,recv_cipher)!=0){dead=true;break;}
          if(!frame(Bytes(out,out+1+outlen))) break;
          phase=2;
        }else{
          NoiseBuffer nb;noise_buffer_init(nb);noise_buffer_set_inout(nb,b.data(),b.size(),b.size());
          if(b.size()<20||noise_cipherstate_decrypt(recv_cipher,&nb)!=0){dead=true;break;}b.resize(nb.size);
          Message m;if(!decode_inner(b,m)){dead=true;break;}auto result=dispatch(n,state,m);
          if(!result.valid){dead=true;break;}if(n.bidirectional && (m.type==51||m.type==62||m.type==33||m.type==54||m.type==32||m.type==30))gateway.queue_command(m,index);send_messages(result.replies);
          if(state.closing)closing=true;
        }
        last_rx=now;
      }
    }
    if(!dead&&!tx.empty()){
      auto sent=::send(fd,tx.data(),std::min<size_t>(tx.size(),1024),0);
      if(sent>0)tx.erase(tx.begin(),tx.begin()+sent);else if(sent<0&&!retryable())dead=true;else if(sent==0)dead=true;
    }
    if(closing&&tx.empty()) dead=true;
    return;
  }
 protected:
  uint8_t phase=0;bool closing=false;Bytes rx,tx;
  noise::NoiseResponderHandshake handshake;
  NoiseCipherState *send_cipher=nullptr,*recv_cipher=nullptr;
};
LoraApiGateway::LoraApiGateway(){listeners_.fill(-1);}
LoraApiGateway::~LoraApiGateway(){clients_.clear();for(int fd:listeners_)if(fd>=0)::close(fd);}
// Physical ESPHome API remains on 6053. Each enrolled peer has its own TCP listener.
void LoraApiGateway::setup(){
  if(std::all_of(key_.begin(),key_.end(),[](uint8_t v){return v==0;})){mark_failed();return;}context_.set_psk(key_.data());
  if(!restore_peers()||!budget_.restore("lap_gw_air",millis())){ESP_LOGE(TAG,"Cannot restore durable radio state");mark_failed();return;}
  ESP_LOGI(TAG,"Restored airtime debt: %u ms",unsigned(budget_.used));
  // Keep the original API port for the first enrolled peer; reserve stable slots thereafter.
  if(!ensure_listener(0)){mark_failed();return;}
  for(unsigned i=1;i<MAX_NODES;++i)if(peers_[i].replay.bound()&&!ensure_listener(i)){mark_failed();return;}
  if(radio_&&radio_->is_ready()&&esp_read_mac(gateway_mac_.data(),ESP_MAC_WIFI_STA)==ESP_OK&&lora_api_wire::reserve_epoch("lap_gateway",gateway_epoch_)&&lora_api_wire::control_key(radio_key_,gateway_mac_,true,down_key_))control_ready_=true;
  if(radio_&&!control_ready_)ESP_LOGE(TAG,"Control unavailable: cannot reserve gateway epoch/key");
  restore_channel_preference();
  arm_restart_announcements();
  ESP_LOGI(TAG,"Waiting for authenticated LoRa nodes, base TCP %u",base_port_);
}
bool LoraApiGateway::set_airtime_override(bool enabled){
 if(!budget_.set_override(enabled,millis()))return false;
 ESP_LOGW(TAG,"Laboratory airtime override %s",enabled?"enabled for up to 30 minutes":"disabled");return true;
}
std::string LoraApiGateway::airtime_status(uint32_t now){
 if(!budget_.ready())return "Budget unavailable";
 const auto left=budget_.remaining(now);
 return std::to_string(budget_.used)+" / "+std::to_string(budget_.effective_limit(now))+" ms used; "+std::to_string(left)+" ms remaining; "+(budget_.override_active(now)?"LAB OVERRIDE":"enforced")+"; normal limit "+std::to_string(budget_.limit_ms)+" ms; next control wait "+std::to_string((budget_.wait_ms(now,54)+999)/1000)+" s";
}
bool LoraApiGateway::restore_peers(){
  if(base_port_>65535u-(MAX_NODES-1))return false;
  for(unsigned i=0;i<MAX_NODES;++i){
    if(!peers_[i].replay.restore(i))return false;
    for(unsigned j=0;j<i;++j)if(peers_[i].replay.bound()&&peers_[j].replay.matches(peers_[i].replay.mac()))return false;
    nodes_[i].port=base_port_+i;nodes_[i].timeout_ms=420000;init_controls(nodes_[i]);
  }
  return true;
}
bool LoraApiGateway::ensure_listener(unsigned slot){
  if(listeners_[slot]>=0)return true;
  auto &n=nodes_[slot];int fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP),one=1;
  sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(n.port);addr.sin_addr.s_addr=htonl(INADDR_ANY);
  if(fd<0||!nonblock(fd)||::setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one))<0||::bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0||::listen(fd,3)<0){if(fd>=0)::close(fd);ESP_LOGE(TAG,"Cannot listen on %u",n.port);return false;}
  listeners_[slot]=fd;return true;
}
int LoraApiGateway::find_peer(const lora_api_wire::Mac &mac)const{
  for(unsigned i=0;i<MAX_NODES;++i){const auto &p=peers_[i];if(p.replay.matches(mac)||(p.candidate.valid&&p.candidate.request.mac==mac))return i;}return -1;
}
int LoraApiGateway::free_peer(uint32_t now)const{
  for(unsigned i=0;i<MAX_NODES;++i){const auto &p=peers_[i];if(!p.replay.bound()&&(!p.candidate.valid||uint32_t(now-p.offer_created)>10000u))return i;}return -1;
}
// The first confirmed join need not be slot zero if candidates overlap.
unsigned LoraApiGateway::sole_slot()const{
  for(unsigned i=0;i<MAX_NODES;++i)if(peers_[i].replay.bound())return i;
  return 0;
}
std::string LoraApiGateway::member_identity(unsigned slot)const{
 if(slot>=MAX_NODES||!peers_[slot].replay.bound())return {};
 const auto &m=peers_[slot].replay.mac();char b[13];std::snprintf(b,sizeof(b),"%02x%02x%02x%02x%02x%02x",m[0],m[1],m[2],m[3],m[4],m[5]);return b;
}
std::string LoraApiGateway::membership_summary()const{
 std::string out;
 for(unsigned i=0;i<MAX_NODES;++i)if(peers_[i].replay.bound()){
  const auto &m=peers_[i].replay.mac();char b[40];std::snprintf(b,sizeof(b),"%u:%02x%02x%02x%02x%02x%02x %s",i+1,m[0],m[1],m[2],m[3],m[4],m[5],nodes_[i].online?"online":"offline");if(!out.empty())out+="; ";out+=b;
 }
 return out.empty()?"No registered nodes":out;
}
bool LoraApiGateway::forget_node(unsigned slot){
 if(slot>=MAX_NODES||survey_owned_||migrating()||discovery_window_||nodes_[slot].online||!peers_[slot].replay.bound()||!radio_idle())return false;
 // Never implicitly evict an offline member. This is an explicit admin operation.
 if(peers_[slot].candidate.valid||!peers_[slot].replay.forget())return false;
 close_node(slot);if(slot&&listeners_[slot]>=0){::close(listeners_[slot]);listeners_[slot]=-1;}
 auto replay=std::move(peers_[slot].replay);peers_[slot]={};peers_[slot].replay=std::move(replay);
 nodes_[slot]={};nodes_[slot].port=base_port_+slot;nodes_[slot].timeout_ms=420000;init_controls(nodes_[slot]);
 return true;
}
bool LoraApiGateway::radio_associated(unsigned i)const{const auto &p=peers_[i];return p.association.valid&&nodes_[i].online&&p.snapshot_header.version==lora_api_wire::ASSOCIATED_VERSION;}
bool LoraApiGateway::radio_idle()const{
  if(tx_.busy()||rx_guard_active_)return false;
  for(const auto &p:peers_)if(p.response_pending||p.offer_pending||!p.commands.empty()||!p.command_packet.empty()||(p.assembly.radio_hold(millis())))return false;
  return true;
}
bool LoraApiGateway::can_schedule_command()const{
  for(const auto &p:peers_)if(p.response_pending||p.offer_pending||(p.assembly.radio_hold(millis())))return false;
  return true;
}
// Receive path: parse, authenticate, reassemble, validate schema, publish cached state.
// Radio operations are scheduled later in loop(), outside the packet callback.
void LoraApiGateway::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
  if(survey_owned_)return;
  finish_tx();
  if(is_failed())return;
  using namespace lora_api_wire;
  Header h; lora_api_wire::Bytes plain,joined;
  if(!parse_header(packet,h))return;
  uint32_t now=millis();
  if(h.version==CONTROL_VERSION){int slot=find_peer(h.mac);if(slot>=0){selected_=unsigned(slot);receive_receipt(packet,now);}return;}
  if(h.version==DISCOVERY_VERSION){receive_join(packet,now);return;}
  if(discovery_window_)return;
  int slot=find_peer(h.mac);
  // Unknown legacy peers cannot expand an authenticated network. Preserve the original migration path only for the first legacy peer.
  if(slot<0){if(h.version!=1||registered_nodes()!=0||require_association_||scan_discovery_||peers_[0].replay.retired())return;for(const auto &p:peers_)if(p.candidate.valid)return;slot=free_peer(now);if(slot<0)return;}
  selected_=unsigned(slot);
  if(h.version==ASSOCIATED_VERSION){if(!peer().association.node_matches(h)||!unseal(peer().association.data,packet,h,plain))return;}
  else if(h.version!=1||selected_!=0||registered_nodes()>1||require_association_||scan_discovery_||peer().association.valid||!unseal(radio_key_,packet,h,plain))return;
  // Duplicate final fragment of an already accepted snapshot: repeat the identical sealed response.
  if(control_ready_&&h.version==peer().snapshot_header.version&&h.index+1==h.count&&same_message(h,peer().snapshot_header)&&!peer().response_packet.empty()&&uint32_t(now-nodes_[selected_].last_rx)<(h.count>LEGACY_CHUNKS?EXTENDED_ASSEMBLY_MS:30000u)){
    if(!peer().response_confirmed&&peer().attempts<5){peer().response_pending=true;peer().response_due=now+250;}return;
  }
  if(!peer().replay.allows(h)||!peer().assembly.accept(h,plain,now,joined))return;
  Snapshot snap;bool modern=false;
  if(is_delta(joined)){uint32_t mask=0;const auto &base=peer().snapshot_header;
    if(h.version!=ASSOCIATED_VERSION||h.mac!=base.mac||h.boot!=base.boot||h.version!=base.version||h.seq<=base.seq||!decode_delta(joined,peer().descriptor,base.seq,snap,mask)){ESP_LOGW(TAG,"DELTA_REJECT seq=%u: missing or mismatched baseline",unsigned(h.seq));return;}
    modern=true;
  }else if(is_compact(joined)){if(h.mac!=peer().snapshot_header.mac||h.boot!=peer().snapshot_header.boot||!decode_values(joined,peer().descriptor,snap)){ESP_LOGD(TAG,"Compact update without matching descriptor; waiting for full snapshot");return;}modern=true;}
  else if(!decode_snapshot(joined,snap,modern))return;
  modern=modern&&control_ready_;
  for(unsigned i=0;i<MAX_NODES;++i)if(i!=selected_&&!nodes_[i].name.empty()&&nodes_[i].name==snap.name){ESP_LOGW(TAG,"Duplicate node hostname rejected: %s",snap.name.c_str());return;}
  auto &n=nodes_[selected_];std::vector<Entity> proposed;std::set<uint32_t> keys;
  for(const auto &f:snap.fields){Entity e;e.id=f.id;e.name=f.name;e.unit=f.unit;e.device_class=f.cls;e.key=entity_key(f.id);e.decimals=f.decimals;e.kind=f.kind;e.minimum=f.minimum;e.maximum=f.maximum;e.step=f.step;e.icon=f.icon;e.category=f.category;e.state_class=f.state_class;e.options=f.options;e.light_modes=f.light_modes;e.cover_traits=f.cover_traits;e.timeout_ms=n.timeout_ms;if(!e.key||!keys.insert(e.key).second)return;proposed.push_back(std::move(e));}
  if(modern){for(const char *id:{"proxy_tx_power","proxy_tx_interval","proxy_request_snapshot","proxy_command_status","proxy_ping","proxy_command_rtt","proxy_airtime_used","proxy_airtime_limit","proxy_airtime_wait","proxy_airtime_override","proxy_lab_enable","proxy_lab_disable"})if(!keys.insert(entity_key(id)).second){ESP_LOGW(TAG,"Reserved control ID collision");return;}}
  append_link_diagnostics(proposed,keys,modern);
  if(!ensure_listener(selected_)||!peer().replay.commit(h)){ESP_LOGE(TAG,"Cannot commit snapshot replay watermark; state rejected");return;}
  // Reconnect only when the advertised entity schema changes; keep entity IDs stable.
  bool schema=n.bidirectional!=modern||n.name!=snap.name||n.friendly!=snap.friendly||n.sensors.size()!=proposed.size();
  if(!schema)for(size_t i=0;i<proposed.size();i++){auto &a=n.sensors[i];auto &b=proposed[i];if(a.id!=b.id||a.name!=b.name||a.unit!=b.unit||a.device_class!=b.device_class||a.decimals!=b.decimals||a.diagnostic!=b.diagnostic||a.kind!=b.kind||a.minimum!=b.minimum||a.maximum!=b.maximum||a.step!=b.step||a.icon!=b.icon||a.category!=b.category||a.state_class!=b.state_class||a.options!=b.options||a.light_modes!=b.light_modes||a.cover_traits!=b.cover_traits){schema=true;break;}}
  if(schema){clear_commands();close_node(selected_);n.bidirectional=modern;n.sensors=std::move(proposed);n.name=snap.name;n.friendly=snap.friendly;
    char compact[13],pretty[18];const auto &b=h.mac;
    std::snprintf(compact,sizeof(compact),"%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5]);
    std::snprintf(pretty,sizeof(pretty),"%02X:%02X:%02X:%02X:%02X:%02X",b[0],b[1],b[2],b[3],b[4],b[5]);n.mac=pretty;n.compact_mac=compact;
    ESP_LOGI(TAG,"Discovered %s MAC=%s %u entities, slot %u TCP %u",n.name.c_str(),n.mac.c_str(),unsigned(n.sensors.size()),selected_,unsigned(n.port));}
  for(size_t i=0;i<snap.fields.size();i++){const auto &f=snap.fields[i];if(f.kind==EntityKind::Text){n.sensors[i].receive_text(f.text,f.text_valid,now);n.last_rx=now;n.received=true;n.online=true;}else {if(f.kind==EntityKind::Light){auto &e=n.sensors[i];e.dirty=e.dirty||e.light_state!=f.light_state;e.light_state=f.light_state;}n.receive(i,f.value,now);}}
  n.receive(snap.fields.size(),rssi,now);n.receive(snap.fields.size()+1,snr,now);
  if(modern){
    if(peer().snapshot_header.boot!=h.boot){clear_commands();peer().receipt_state_seq=0;n.command_rtt.received=false;n.command_rtt.dirty=true;if(n.immediate)close_node(selected_);n.immediate=false;n.max_power=10;n.hardware_max=10;n.radio_profile=0;n.airtime=false;n.lab_override_allowed=false;for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})e->received=false;n.power.received=false;n.interval.received=false;n.power.dirty=true;n.interval.dirty=true;peer().queued=Operation::None;n.status("Idle (new node session)");}
    peer().descriptor=snap; // Retain the complete accepted state as the next delta baseline.
    if(is_delta(joined))ESP_LOGD(TAG,"DELTA_RX seq=%u bytes=%u",unsigned(h.seq),unsigned(joined.size()));
    for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
    peer().snapshot_header=h;prepare_response(h,now);
  }else{clear_commands();n.immediate=false;n.max_power=10;n.hardware_max=10;n.radio_profile=0;n.airtime=false;n.lab_override_allowed=false;peer().response_packet.clear();peer().response_pending=false;peer().queued=peer().inflight=Operation::None;peer().descriptor={};}
  peer().rssi=rssi;peer().snr=snr;ESP_LOGD(TAG,"Accepted snapshot %u RSSI %.1f SNR %.1f; slot %u (%s)",unsigned(h.seq),rssi,snr,selected_,n.name.c_str());
}
// Only a fresh, session-key authenticated confirmation activates an association.
// A replayed request may solicit an offer, but cannot enroll without knowing the
// new gateway challenge. Keep the candidate separate from the active session.
void LoraApiGateway::receive_join(const lora_api_wire::Bytes &packet,uint32_t now){
 using namespace lora_api_wire;
 if(!discovery_enabled_||!control_ready_||(!scan_discovery_&&!discovery_window_&&active_phy_!=Phy{})||migrating())return;
 Header h;Key k; lora_api_wire::Bytes raw;JoinMessage m;
 if(!parse_header(packet,h)||h.version!=DISCOVERY_VERSION||h.count!=1)return;
 int slot=find_peer(h.mac);
 if(discovery_window_)for(unsigned i=0;i<MAX_NODES;++i)if(peers_[i].candidate.valid&&int(i)!=slot)return;
 if(slot<0){
   if(!discovery_key(radio_key_,h.mac,false,k)||!unseal(k,packet,h,raw)||!decode_join(raw,m)||m.kind!=JoinKind::Request||m.network!=network_||m.scan!=scan_discovery_||m.profile.phy()!=(scan_discovery_?active_phy_:Phy{}))return;
   // Admit new peers on the rendezvous window or operating SCAN channel.
   if(registered_nodes()&&peers_[0].replay.bound()&&nodes_[0].online&&!radio_associated(0))return;
   if(migrating())return;
   slot=free_peer(now);if(slot<0){ESP_LOGW(TAG,"Node registry full");return;}
   peers_[slot].candidate={};peers_[slot].offer_pending=false;
 }
 selected_=unsigned(slot);
 if(!peer().replay.can_pair(h))return;

 if(peer().association.valid&&(h.mac!=peer().association.request.mac||h.boot<peer().association.request.boot))return;
 if(peer().candidate.valid&&uint32_t(now-peer().offer_created)<=10000u&&peer().candidate.node_matches(h)&&
    unseal(peer().candidate.up,packet,h,raw)&&decode_join(raw,m)&&m.kind==JoinKind::Confirm&&
    m.network==network_&&m.scan==scan_discovery_&&m.profile.phy()==(scan_discovery_?active_phy_:Phy{})&&refers_to(m,peer().candidate.offer)&&h.seq>peer().candidate.request.seq){
  // A window join hands only this node off to the existing operating channel.
  // Retune outside the RX callback; other enrolled peers stay on their channel.
  if(discovery_window_)window_end_=now;
  if(!ensure_listener(selected_)||!peer().replay.enroll(h)){ESP_LOGE(TAG,"Cannot persist node enrollment");return;}
  peer().association=peer().candidate;peer().candidate={};peer().offer_pending=false;
  clear_commands();peer().response_pending=false;peer().response_packet.clear();peer().inflight=peer().queued=Operation::None;
  auto &n=nodes_[selected_];n.immediate=false;n.power.received=false;n.interval.received=false;n.status("Awaiting associated snapshot");
  n.online=false;close_node(selected_);peer().descriptor={};peer().snapshot_header={};peer().assembly={};peer().receipt_state_seq=0;
  ESP_LOGI(TAG,"LoRa association confirmed, node epoch %u; slot %u, TCP %u, registered %u",unsigned(h.boot),selected_,unsigned(nodes_[selected_].port),registered_nodes());return;
 }
 if(!discovery_key(radio_key_,h.mac,false,k)||!unseal(k,packet,h,raw)||!decode_join(raw,m)||
    m.kind!=JoinKind::Request||m.network!=network_||m.scan!=scan_discovery_||m.profile.phy()!=(scan_discovery_?active_phy_:Phy{}))return;
 if(peer().association.valid&&h.boot==peer().association.request.boot&&h.seq<=peer().association.request.seq)return;
 if(peer().candidate.valid&&uint32_t(now-peer().offer_created)<=10000u){
  // Do not let a competing/replayed request overwrite a live challenge.
  if(h.mac!=peer().candidate.request.mac||h.boot<peer().candidate.request.boot||
      (h.boot==peer().candidate.request.boot&&h.seq<peer().candidate.request.seq))return;
  if(same_message(h,peer().candidate.request)){peer().offer_pending=true;peer().offer_due=now+250;return;}
 }
 if(control_seq_==UINT32_MAX){control_ready_=false;return;}
 Header offer{gateway_mac_,gateway_epoch_,++control_seq_,0,1,DISCOVERY_VERSION};
 if(!peer().candidate.derive(radio_key_,h,offer,network_))return;
 JoinMessage response;response.kind=JoinKind::Offer;response.network=network_;
 response.target=h.mac;response.epoch=h.boot;response.sequence=h.seq;
 response.scan=scan_discovery_;if(response.scan)response.profile.set_phy(active_phy_);else if(discovery_window_){response.operating_khz=active_channel_;response.operating_phy=active_phy_;}raw=encode_join(response);
 peer().offer_packet.clear();if(!discovery_key(radio_key_,gateway_mac_,true,k)||!seal(k,offer,raw.data(),raw.size(),peer().offer_packet)){peer().candidate={};return;}
 peer().offer_created=now;peer().offer_due=now+250;peer().offer_pending=true;
 ESP_LOGD(TAG,"Authenticated join request; mode %s, channel %u kHz",scan_discovery_?"SCAN":"RENDEZVOUS",unsigned(scan_discovery_?active_channel_:BOOTSTRAP_KHZ));
}
// Bounded low-priority restart hint on the saved operating PHY. Ordinary
// traffic wins; every transmission uses the same durable airtime budget.
void LoraApiGateway::arm_restart_announcements(){
 restart_remaining_=restart_announcements_&&discovery_enabled_&&control_ready_&&registered_nodes()?3:0;
 restart_started_=millis();restart_due_=restart_started_+500;
}
void LoraApiGateway::pump_restart_announcement(uint32_t now){
 using namespace lora_api_wire;
 if(!restart_remaining_)return;
 if(uint32_t(now-restart_started_)>=30000u||online_nodes()==registered_nodes()){restart_remaining_=0;return;}
 if(migrating()||discovery_window_||!deadline_reached(now,restart_due_)||!radio_idle()||!tx_.ready(radio_))return;
 for(const auto &p:peers_)if(p.candidate.valid)return;
 if(control_seq_==UINT32_MAX){restart_remaining_=0;return;}
 JoinMessage m;m.kind=JoinKind::Restart;m.network=network_;m.scan=scan_discovery_;
 if(m.scan)m.profile.set_phy(active_phy_);
 auto raw=encode_join(m);Key k;
 Header h{gateway_mac_,gateway_epoch_,++control_seq_,0,1,DISCOVERY_VERSION};
 if(raw.empty()||!discovery_key(radio_key_,gateway_mac_,true,k)||!seal(k,h,raw.data(),raw.size(),restart_packet_)){restart_remaining_=0;return;}
 if(!budget_.reserve(now,restart_packet_.size(),true)){restart_due_=now+4000;return;}
 if(!tx_.start(radio_,restart_packet_)){restart_due_=now+500;return;}
 --restart_remaining_;restart_due_=now+4000;++tx_started_;tx_kind_=TxKind::Restart;tx_peer_=0;finish_tx();
}
void LoraApiGateway::pump_join(uint32_t now){
 if(peer().candidate.valid&&uint32_t(now-peer().offer_created)>10000u){peer().candidate={};peer().offer_pending=false;}
 if(!peer().offer_pending||tx_.busy()||int32_t(now-peer().offer_due)<0||peer().response_pending||
    (peer().assembly.radio_hold(now)))return;
 if(!tx_.ready(radio_))return;
 if(!budget_.reserve(now,peer().offer_packet.size())){peer().offer_pending=false;return;}
 if(tx_.start(radio_,peer().offer_packet)){peer().offer_pending=false;++tx_started_;tx_kind_=TxKind::JoinOffer;tx_peer_=selected_;finish_tx();}
 else peer().offer_due=now+100;
}
void LoraApiGateway::restore_channel_preference(){
 using namespace lora_api_wire;
 nvs_handle_t h;uint32_t value=BOOTSTRAP_KHZ;
 if(nvs_open("lap_channel",NVS_READONLY,&h)==ESP_OK){
  if(nvs_get_u32(h,"preferred",&value)==ESP_OK){
   Phy p;if(channel_allowed(value,channel_mask_))p.khz=value;else if(!decode_phy(value,p))p.khz=0;
   if(profile_allowed(p)){preferred_phy_=p;preferred_channel_=p.khz;}
  }
  nvs_close(h);
 }
 // The NVS value is the durable commit decision. On reboot do not guess
 // from a partially completed transaction or move the established network.
 if(preferred_phy_!=Phy{}){
  if(tune(preferred_phy_)){active_phy_=preferred_phy_;active_channel_=preferred_channel_;migration_status_="Saved operating channel active; awaiting nodes";}
  else {migration_status_="Saved operating channel retune failed";mark_failed();}
 }
 next_window_=millis()+17000;
}
bool LoraApiGateway::save_channel_preference(uint32_t khz){
 nvs_handle_t h;if(nvs_open("lap_channel",NVS_READWRITE,&h)!=ESP_OK)return false;
 auto e=nvs_set_u32(h,"preferred",active_phy_.fixed_modulation()?khz:lora_api_wire::phy_code(active_phy_));if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
 if(e==ESP_OK){preferred_channel_=khz;preferred_phy_=active_phy_;}
 return e==ESP_OK;
}
bool LoraApiGateway::tune(const lora_api_wire::Phy &p){if(!p.valid(channel_mask_)||!lora_api_wire::tune_phy(radio_,p))return false;budget_.phy=p;return true;}
bool LoraApiGateway::survey_acquire(){
#if LAP_NATIVE_ASYNC
 return false; // Shared SPI access is qualified only against the legacy driver.
#else
 if(survey_owned_||survey_should_yield()||is_failed()||!control_ready_||migrating()||discovery_window_||!radio_idle()||!tx_.ready(radio_))return false;
 for(const auto &p:peers_)if(p.candidate.valid)return false;
 if(restart_remaining_)return false;
 if(!scan_discovery_&&active_phy_!=lora_api_wire::Phy{}&&lora_api_wire::deadline_reached(millis(),next_window_))return false;
 survey_owned_=true;return true;
#endif
}
bool LoraApiGateway::survey_should_yield() const{
 for(const auto &p:peers_)if(!p.commands.empty()||p.queued!=lora_api_wire::Operation::None)return true;
 return false;
}
bool LoraApiGateway::survey_restore(){
 if(!survey_owned_)return false;
 return tune(active_phy_);
}
bool LoraApiGateway::request_channel(uint32_t khz){auto p=active_phy_;p.khz=khz;return request_profile(p);}
bool LoraApiGateway::request_profile(const lora_api_wire::Phy &p){
 const auto khz=p.khz;
 using namespace lora_api_wire;
 if(survey_owned_){migration_status_="Survey owns radio; stop survey or retry";return false;}
 if(migrating())return false;
 if(scan_discovery_&&!scan_phy_allowed(p,channel_mask_,scan_presets_)){migration_status_="Profile outside configured SCAN catalog";return false;}
 if(!p.valid(channel_mask_)){migration_status_="Invalid operating profile or channel bandwidth";return false;}
 if(!control_ready_){migration_status_="Radio not ready";return false;}
 if(p==active_phy_)return true;
 // Freeze durable membership, not merely the currently reachable peers.
 uint16_t members=0;
 for(unsigned i=0;i<MAX_NODES;++i){
  const auto &p=peers_[i];
  if(p.candidate.valid&&uint32_t(millis()-p.offer_created)<=10000u){migration_status_="Node joining; retry after association";return false;}
  if(!p.replay.bound())continue;
  if(!radio_associated(i)||!nodes_[i].immediate){migration_status_="Migration blocked: member offline or unassociated";return false;}
  if(!p.commands.empty()||!p.command_packet.empty()){migration_status_="Command queue busy; retry";return false;}
  members|=uint16_t(1u<<i);
 }
 if(!members){migration_status_="Associated node required";return false;}
 if(((phy_code(p)&WIDE_PHY)&&group_id_>=1023u)||group_id_>=32767u||((phy_code(p)&EXT_PHY)&&group_id_>=4095u)){migration_status_="Transaction ID exhausted; restart gateway";return false;}
 previous_channel_=active_channel_;requested_channel_=khz;previous_phy_=active_phy_;requested_phy_=p;profile_transaction_=!p.fixed_modulation()||!active_phy_.fixed_modulation()||!p.valid()||!active_phy_.valid();
 group_members_=members;++group_id_;group_token_=profile_transaction_?profile_token(group_id_,p):channel_token(group_id_,khz);group_durable_=false;
 group_phase(MigrationPhase::Prepare,millis());return true;
}
// Discovery windows change only the physical tuning, never the committed
// network profile. A joining node receives an authenticated handoff hint.
bool LoraApiGateway::pump_channel(uint32_t now){
 using namespace lora_api_wire;
 if(group_phase_!=MigrationPhase::Idle)return pump_group(now);
 if(discovery_window_){
  bool pending=false;
  for(auto &p:peers_){if(p.candidate.valid&&uint32_t(now-p.offer_created)>10000u){p.candidate={};p.offer_pending=false;}pending|=p.candidate.valid;}
  if(!pending&&deadline_reached(now,window_end_)){
   if(!tx_.ready(radio_))return true;
   if(!tune(active_phy_)){migration_status_="Rendezvous return retune failed";return true;}
   discovery_window_=false;
   // Vary rendezvous timing so periodic client probes cannot repeatedly miss the window.
   const uint32_t base=online_nodes()<registered_nodes()?10000u:14000u;
   next_window_=now+base+20*retry_jitter(gateway_mac_,gateway_epoch_,now,1);return true;
  }
  if(!rx_guard_active_)for(unsigned j=0;j<MAX_NODES;++j){selected_=(next_peer_+j)%MAX_NODES;if(peer().offer_pending){pump_join(now);break;}}
  return true;
 }
 if(!scan_discovery_&&active_phy_!=Phy{}&&deadline_reached(now,next_window_)&&radio_idle()&&tx_.ready(radio_)){
  if(!tune(Phy{})){migration_status_="Rendezvous retune failed";return true;}
  discovery_window_=true;window_end_=now+(online_nodes()<registered_nodes()?4000u:2500u);ESP_LOGD(TAG,"Rendezvous window opened");return true;
 }
 return false;
}
// Only one directed command is outstanding at a time. This keeps receipt
// correlation explicit and avoids synchronized responses on a half-duplex PHY.
void LoraApiGateway::group_phase(MigrationPhase phase,uint32_t now){
 group_phase_=phase;group_done_=0;group_wait_slot_=-1;group_failed_=false;channel_deadline_=now+lora_api_wire::CHANNEL_PHASE_MS+(profile_transaction_?8*lora_api_wire::phy_airtime_ms(80,budget_.phy):0u);
 const char *names[]={"Idle","Prepare","Commit","Verify","Finalize","Recover"};
 migration_status_=std::string(names[unsigned(phase)])+" 0/"+std::to_string(registered_nodes());
}
void LoraApiGateway::group_receipt(lora_api_wire::Operation op,bool accepted){
 using namespace lora_api_wire;
 Operation expected=group_phase_==MigrationPhase::Prepare?Operation::ChannelPrepare:group_phase_==MigrationPhase::Commit?Operation::ChannelCommit:group_phase_==MigrationPhase::Verify?Operation::ChannelVerify:group_phase_==MigrationPhase::Finalize?Operation::ChannelFinalize:Operation::None;
 if(profile_transaction_&&expected!=Operation::None)expected=Operation(unsigned(expected)+4);
 if(op!=expected||group_wait_slot_!=int(selected_))return;
 if(!accepted){ESP_LOGW(TAG,"Migration phase %u rejected by slot %u",unsigned(group_phase_),selected_+1);group_failed_=true;return;}
 group_done_|=uint16_t(1u<<selected_);group_wait_slot_=-1;nodes_[selected_].last_rx=millis();
 if(group_phase_==MigrationPhase::Commit)group_retune_due_=millis()+800;
 const char *names[]={"Idle","Prepare","Commit","Verify","Finalize","Recover"};
 unsigned count=0;for(unsigned i=0;i<MAX_NODES;++i)if(group_done_&(1u<<i))++count;
 migration_status_=std::string(names[unsigned(group_phase_)])+" "+std::to_string(count)+"/"+std::to_string(registered_nodes());
 ESP_LOGI(TAG,"%s",migration_status_.c_str());
}
void LoraApiGateway::group_end(bool success){
 for(unsigned i=0;i<MAX_NODES;++i)if(group_members_&(1u<<i)){
  selected_=i;clear_commands();
  if(!success){peer().association={};peer().candidate={};peer().offer_pending=false;peer().response_pending=false;peer().response_packet.clear();peer().assembly={};nodes_[i].online=false;close_node(i);}
 }
 group_phase_=MigrationPhase::Idle;group_members_=group_done_=0;group_wait_slot_=-1;group_token_=0;
 requested_channel_=0;channel_trial_=false;next_window_=millis()+17000;
}
bool LoraApiGateway::pump_group(uint32_t now){
 using namespace lora_api_wire;
 // A user may select a channel during an idle rendezvous window. End the
 // window before sending PREPARE, which must be sent on the old operating PHY.
 if(discovery_window_){
  if(rx_guard_active_||!tx_.ready(radio_))return true;
  if(!tune(previous_phy_)){migration_status_="Rendezvous return retune failed";group_phase_=MigrationPhase::Recover;return true;}
  discovery_window_=false;return true;
 }
 if(group_phase_==MigrationPhase::Recover){
  if(!tx_.ready(radio_))return true;
  if(!tune(previous_phy_)){migration_status_="Recovery retune failed";return true;}
  active_phy_=previous_phy_;active_channel_=previous_channel_;group_end(false);migration_status_="Recovered on previous channel; waiting for members";return true;
 }
 if(group_wait_slot_>=0){auto &p=peers_[unsigned(group_wait_slot_)];if(p.commands.empty()&&p.command_packet.empty()){ESP_LOGW(TAG,"Migration phase %u missing confirmation from slot %u",unsigned(group_phase_),unsigned(group_wait_slot_)+1);group_failed_=true;}}
 if(group_failed_||deadline_reached(now,channel_deadline_)){
  ESP_LOGW(TAG,"Migration phase %u failed or expired; durable=%u",unsigned(group_phase_),unsigned(group_durable_));
  if(group_durable_){ // Durable commit is irreversible; a missing final receipt requires reconciliation, not rollback.
   // Do not advertise a missing finalization as an online, confirmed device.
   // A valid subsequent snapshot or rediscovery will restore its availability.
   for(unsigned i=0;i<MAX_NODES;++i)if((group_members_&(1u<<i))&&!(group_done_&(1u<<i))){nodes_[i].online=false;close_node(i);}
   group_end(true);migration_status_="Channel committed; finalization incomplete, awaiting rediscovery";return true;
  }
  if(group_phase_==MigrationPhase::Prepare){group_end(true);migration_status_="Migration aborted before commit: missing or rejected READY";return true;}
  group_phase_=MigrationPhase::Recover;return true;
 }
 if(group_done_==group_members_){
  if(group_phase_==MigrationPhase::Prepare){group_phase(MigrationPhase::Commit,now);return true;}
  if(group_phase_==MigrationPhase::Commit){
   if(rx_guard_active_||!deadline_reached(now,group_retune_due_)||!tx_.ready(radio_))return true;
   if(!tune(requested_phy_)){group_phase_=MigrationPhase::Recover;return true;}
   active_phy_=requested_phy_;active_channel_=requested_channel_;channel_trial_=true;
   group_phase(MigrationPhase::Verify,now);return true;
  }
  if(group_phase_==MigrationPhase::Verify){
   if(!save_channel_preference(active_channel_)){ESP_LOGE(TAG,"Cannot persist verified channel; rolling back");group_phase_=MigrationPhase::Recover;return true;}
   group_durable_=true;group_phase(MigrationPhase::Finalize,now);return true;
  }
  if(group_phase_==MigrationPhase::Finalize){group_end(true);migration_status_="Operating channel verified by all members";return true;}
 }
 if(group_wait_slot_<0){
  for(unsigned i=0;i<MAX_NODES;++i)if((group_members_&(1u<<i))&&!(group_done_&(1u<<i))){
   Operation op=group_phase_==MigrationPhase::Prepare?Operation::ChannelPrepare:group_phase_==MigrationPhase::Commit?Operation::ChannelCommit:group_phase_==MigrationPhase::Verify?Operation::ChannelVerify:Operation::ChannelFinalize;
   if(profile_transaction_)op=Operation(unsigned(op)+4);
   if(!radio_associated(i)){group_failed_=true;return true;}
   peers_[i].commands.push_back({op,group_token_,now});group_wait_slot_=int(i);break;
  }
 }
 return false;
}
void LoraApiGateway::queue_command(const protocol::Message &m,unsigned slot){
  if(slot>=MAX_NODES)return;
  selected_=slot;
  using namespace lora_api_wire;
  uint32_t key=0;float value=0;std::string option;LightCommand light;auto &n=nodes_[selected_];
  if(!control_ready_||!n.online||!n.bidirectional||!n.power.received||!(m.type==32?parse_light_command(m,key,light):m.type==54?parse_select_command(m,key,option):m.type==30?parse_cover_command(m,key,value):parse_command(m,key,value)))return;
  if(migrating()){n.status("Network migration in progress");return;}
  Operation op=Operation::None;
  if(m.type==51&&key==n.power.key)op=Operation::Power;
  if(m.type==51&&key==n.interval.key)op=Operation::Interval;
  if(m.type==62&&key==entity_key("proxy_request_snapshot"))op=Operation::Snapshot;
  if(m.type==62&&n.immediate&&key==entity_key("proxy_ping"))op=Operation::Ping;
  if(m.type==62&&n.immediate&&n.airtime&&n.lab_override_allowed){if(key==entity_key("proxy_lab_enable")){op=Operation::AirtimeOverride;value=1;}else if(key==entity_key("proxy_lab_disable")){op=Operation::AirtimeOverride;value=0;}}
  if(op==Operation::None){
    if(!n.immediate||!peer().association.valid||peer().snapshot_header.version!=ASSOCIATED_VERSION)return;
    if(survey_owned_){n.status("Radio in monitor mode; retry after Stop");return;}
    for(size_t i=0;i<peer().descriptor.fields.size();++i){const auto &f=peer().descriptor.fields[i];if(entity_key(f.id)!=key)continue;
      if(m.type==33&&f.kind==EntityKind::Switch&&(value==0||value==1))op=Operation::SetSwitch;
      else if(m.type==62&&f.kind==EntityKind::Button&&value==0)op=Operation::PressButton;
      else if(m.type==51&&f.kind==EntityKind::Number&&number_allowed(value,f.minimum,f.maximum,f.step))op=Operation::SetNumber;
      else if(m.type==54&&f.kind==EntityKind::Select){auto it=std::find(f.options.begin(),f.options.end(),option);if(it!=f.options.end()){op=Operation::SetSelect;value=float(it-f.options.begin());}}
      else if(m.type==32&&f.kind==EntityKind::Light&&light_allowed(f,light))op=Operation::SetLight;
      else if(m.type==30&&f.kind==EntityKind::Cover&&cover_allowed(f.cover_traits,value))op=Operation::SetCover;
      if(op==Operation::None){n.status("Invalid actuator command");return;}
      const auto hash=schema_fingerprint(peer().descriptor);if(!hash)return;
      if(op==Operation::SetCover&&cover_stop(value)){
        // Cancel pending motion for this cover, but never mutate an authenticated in-flight frame.
        auto &q=peer().commands;
        q.erase(std::remove_if(q.begin(),q.end(),[&](const auto &j){return j.op==Operation::SetCover&&j.value==int32_t(i)&&!cover_stop(j.argument);}),q.end());
        if(q.size()>=5){n.status("STOP queue full");return;}
        q.push_front({op,int32_t(i),millis(),hash,value,light});n.status("Queued: cover STOP");return;
      }
      if(peer().commands.size()>=4){n.status("Command queue full");return;}
      peer().commands.push_back({op,int32_t(i),millis(),hash,value,light});n.status("Queued: actuator");return;
    }return;
  }
  // Monitor ownership is exclusive: reject rather than queue a stale command.
  if(survey_owned_){n.status("Radio in monitor mode; retry after Stop");n.power.dirty=true;n.interval.dirty=true;return;}
  if(value<-3||value>600||std::floor(value)!=value||!valid_operation(op,int32_t(value))||(op==Operation::Power&&value>n.max_power)){n.status("Invalid command");n.power.dirty=true;n.interval.dirty=true;return;}
  if(n.immediate){
    // FIFO, bounded; never replace an in-flight authenticated command.
    if(peer().commands.size()>=4){n.status("Command queue full");return;}
    peer().commands.push_back({op,int32_t(value),millis()});n.status("Queued: immediate");return;
  }
  if(peer().queued!=Operation::None|| (peer().inflight!=Operation::None&&!peer().response_confirmed)){ESP_LOGW(TAG,"Command busy; retry after confirmation");return;}
  peer().queued=op;peer().queued_value=int32_t(value);peer().queued_at=millis();n.status("Queued: next uplink");
  ESP_LOGI(TAG,"Queued command %u value %d for next snapshot",unsigned(op),int(peer().queued_value));
}
// Snapshot ACK has its own slot; legacy nodes can still receive a piggybacked command.
void LoraApiGateway::prepare_response(const lora_api_wire::Header &h,uint32_t now){
  using namespace lora_api_wire;
  if(peer().inflight!=Operation::None&&!peer().response_confirmed){ESP_LOGW(TAG,"Previous command unconfirmed");nodes_[selected_].status("Unconfirmed");}
  peer().inflight=Operation::None;peer().response_packet.clear();peer().response_pending=false;peer().response_confirmed=false;peer().attempts=0;
  if(control_seq_==UINT32_MAX){control_ready_=false;return;}
  Control c;c.target=h.mac;c.epoch=h.boot;c.sequence=h.seq;
  if(peer().queued!=Operation::None&&uint32_t(now-peer().queued_at)<=660000u){c.op=peer().queued;c.value=peer().queued_value;peer().inflight=peer().queued;nodes_[selected_].status("Awaiting confirmation");}
  if(peer().queued!=Operation::None&&c.op==Operation::None)nodes_[selected_].status("Expired");
  peer().queued=Operation::None;
  peer().response_header={gateway_mac_,gateway_epoch_,++control_seq_,0,1,CONTROL_VERSION};
  auto b=encode_control(c);
  if(!seal(peer().snapshot_header.version==ASSOCIATED_VERSION?peer().association.down:down_key_,peer().response_header,b.data(),b.size(),peer().response_packet)){if(peer().inflight!=Operation::None)nodes_[selected_].status("Encryption failed");peer().inflight=Operation::None;return;}
  peer().response_due=now+250;peer().response_pending=true;
}
void LoraApiGateway::receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now){
  using namespace lora_api_wire;
  Header h;Key k; lora_api_wire::Bytes b;Receipt r;
  if(!control_ready_||!nodes_[selected_].bidirectional||!parse_header(packet,h)||h.version!=CONTROL_VERSION||h.count!=1||h.mac!=peer().snapshot_header.mac||h.boot!=peer().snapshot_header.boot)return;
  if(peer().snapshot_header.version==ASSOCIATED_VERSION){if(!peer().association.node_matches(h))return;k=peer().association.up;}
  else if(!control_key(radio_key_,h.mac,false,k))return;
  if(!unseal(k,packet,h,b)||!decode_receipt(b,r))return;
  if(r.target!=gateway_mac_||!nodes_[selected_].online)return;
  const bool command=!peer().command_packet.empty()&&r.epoch==peer().command_header.boot&&r.sequence==peer().command_header.seq;
  const bool ack=!peer().response_packet.empty()&&!peer().response_confirmed&&r.epoch==peer().response_header.boot&&r.sequence==peer().response_header.seq;
  if(!command&&!ack)return;
  if(ack){peer().response_confirmed=true;peer().response_pending=false;}
  auto &n=nodes_[selected_];
  // Authenticated capabilities are session-local; reconnect API clients to refresh number bounds.
  if(n.immediate!=r.immediate||n.max_power!=r.max_power||n.hardware_max!=r.hardware_max||n.radio_profile!=r.profile||n.airtime!=r.airtime||n.lab_override_allowed!=r.lab_override_allowed){
    n.immediate=r.immediate;n.max_power=r.max_power;n.hardware_max=r.hardware_max;n.radio_profile=r.profile;n.airtime=r.airtime;n.lab_override_allowed=r.lab_override_allowed;
    if(r.immediate)ESP_LOGI(TAG,"Node capabilities: effective TX -3..%d dBm, declared hardware max %u dBm, policy %u",int(r.max_power),unsigned(r.hardware_max),unsigned(r.profile));
    close_node(selected_);
  }
  // An older cached ACK may arrive after a newer command receipt. Do not roll back displayed state.
  if(h.seq>peer().receipt_state_seq){
  peer().receipt_state_seq=h.seq;
  if(r.airtime){n.airtime_used.receive(float(r.airtime_used),now);n.airtime_limit.receive(float(r.airtime_limit),now);n.airtime_wait.receive(float(r.airtime_wait),now);n.airtime_override.receive(r.lab_override_active?1.0f:0.0f,now);}
  n.power.receive(r.power,now);n.interval.receive(r.interval,now);
  n.timeout_ms=std::max<uint32_t>(420000u,2*r.interval*1000u+60000u);for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
  n.power.dirty=true;n.interval.dirty=true;
  if(n.sensors.size()>=2){n.sensors[n.sensors.size()-2].receive(r.rssi,now);n.sensors[n.sensors.size()-1].receive(r.snr,now);}
  }
  if(command){
    if(group_phase_!=MigrationPhase::Idle)group_receipt(peer().active_command,r.status==0);
    char status[96];std::snprintf(status,sizeof(status),"%s; %u ms; %u attempts",r.status?"Rejected":actuator_operation(peer().active_command)?"Accepted (awaiting state)":"Confirmed",unsigned(now-peer().command_started),peer().command_attempts);
    n.command_rtt.receive(float(now-peer().command_started),now);n.status(status);ESP_LOGI(TAG,"Immediate command %u %s; TX %d dBm, interval %u s",unsigned(peer().active_command),status,int(r.power),unsigned(r.interval));
    peer().command_packet.clear();peer().active_command=Operation::None;return;
  }
  if(peer().inflight!=Operation::None){n.status(r.status?"Rejected":"Confirmed");ESP_LOGI(TAG,"Command %u result %s; TX %d dBm, interval %u s",unsigned(peer().inflight),r.status?"rejected":"confirmed",int(r.power),unsigned(r.interval));}
  else ESP_LOGD(TAG,"Snapshot ACK confirmed; downlink RSSI %.1f SNR %.1f",r.rssi,r.snr);
  peer().inflight=Operation::None;
}
// The timer starts at TX completion. Ignore completions from a superseded slot.
void LoraApiGateway::finish_tx(){
  int result;if(!tx_.take(result))return;
  const auto kind=tx_kind_;tx_kind_=TxKind::None;
  // The shared driver completes the TX belonging to this peer, not the most recently received peer.
  unsigned saved=selected_;selected_=tx_peer_;
  // Reserve a short receive opportunity for the addressed peer to answer.
  // With multiple nodes, issuing a second downlink immediately can collide
  // with the first peer's receipt on the shared half-duplex channel.
  if(registered_nodes()>1||migrating()){rx_guard_until_=millis()+600+std::max(lora_api_wire::phy_airtime_ms(80,budget_.phy),lora_api_wire::airtime_ms(80))-lora_api_wire::airtime_ms(80);rx_guard_active_=true;}
  if(kind==TxKind::Restart){restart_packet_.clear();ESP_LOGD(TAG,"Gateway restart announcement radio result %d",result);}
  else if(kind==TxKind::JoinOffer){ESP_LOGD(TAG,"Join offer radio result %d",result);}
  else if(kind==TxKind::Response&&tx_seq_==peer().response_header.seq){
    ESP_LOGD(TAG,"Downlink %u attempt %u result %d",unsigned(tx_seq_),peer().attempts,result);
    if(channel_trial_)ESP_LOGD(TAG,"Trial ACK TX %u kHz, %u bytes, elapsed %u ms, result %d",unsigned(active_channel_),unsigned(peer().response_packet.size()),unsigned(millis()-trial_tx_started_),result);
    peer().response_pending=!peer().response_confirmed&&peer().attempts<3;peer().response_due=millis()+2500+std::max(lora_api_wire::phy_airtime_ms(80,budget_.phy),lora_api_wire::airtime_ms(80))-lora_api_wire::airtime_ms(80)+lora_api_wire::retry_jitter(gateway_mac_,gateway_epoch_,tx_seq_,peer().attempts);
  }else if(kind==TxKind::Command&&tx_seq_==peer().command_header.seq){
    ESP_LOGD(TAG,"Immediate downlink %u attempt %u result %d",unsigned(tx_seq_),peer().command_attempts,result);
    peer().command_due=millis()+1500u+std::max(lora_api_wire::phy_airtime_ms(80,budget_.phy),lora_api_wire::airtime_ms(80))-lora_api_wire::airtime_ms(80)+peer().command_attempts*350u+lora_api_wire::retry_jitter(gateway_mac_,gateway_epoch_,tx_seq_,peer().command_attempts);
  }
  selected_=saved;
}
void LoraApiGateway::pump_response(uint32_t now){
  if(tx_.busy())return;
  if(!peer().response_pending){if(peer().inflight!=lora_api_wire::Operation::None&&!peer().response_confirmed&&uint32_t(now-peer().response_due)<0x80000000u){ESP_LOGW(TAG,"Command unconfirmed after retries");nodes_[selected_].status("Unconfirmed");peer().inflight=lora_api_wire::Operation::None;}return;}
  if(int32_t(now-peer().response_due)<0)return;
  if(!nodes_[selected_].online||!radio_||peer().attempts>=5||uint32_t(now-nodes_[selected_].last_rx)>30000u){peer().response_pending=false;if(peer().inflight!=lora_api_wire::Operation::None)nodes_[selected_].status("Unconfirmed");peer().inflight=lora_api_wire::Operation::None;return;}
  if(!tx_.ready(radio_))return;
  if(!budget_.reserve(now,peer().response_packet.size())){peer().response_pending=false;if(peer().inflight!=lora_api_wire::Operation::None)nodes_[selected_].status("Duty budget exhausted");peer().inflight=lora_api_wire::Operation::None;ESP_LOGW(TAG,"Downlink duty budget exhausted");return;}
  trial_tx_started_=millis();
  if(!tx_.start(radio_,peer().response_packet)){peer().response_due=now+100;return;}
  ++peer().attempts;++tx_started_;tx_kind_=TxKind::Response;tx_peer_=selected_;tx_seq_=peer().response_header.seq;finish_tx();
}
void LoraApiGateway::clear_commands(){peer().commands.clear();peer().command_packet.clear();peer().active_command=lora_api_wire::Operation::None;}
void LoraApiGateway::pump_command(uint32_t now){
  using namespace lora_api_wire;
  auto &n=nodes_[selected_];
  if(!n.online||!n.immediate||!control_ready_||!radio_){if(!peer().commands.empty()||!peer().command_packet.empty())n.status("Node unavailable");clear_commands();return;}
  if(tx_.busy())return;
  // ACKs and an active fragmented uplink have priority. SX1262 is half duplex.
  if(peer().response_pending||(!peer().response_packet.empty()&&!peer().response_confirmed&&int32_t(now-peer().response_due)<0)||
     (peer().assembly.radio_hold(now)))return;
  if(peer().command_packet.empty()){
    while(!peer().commands.empty()&&uint32_t(now-peer().commands.front().at)>30000u){peer().commands.pop_front();n.status("Command expired");}
    if(peer().commands.empty())return;
    if(control_seq_==UINT32_MAX){control_ready_=false;clear_commands();return;}
    auto job=peer().commands.front();peer().commands.pop_front();peer().active_command=job.op;
    Control c;c.target=peer().snapshot_header.mac;c.epoch=peer().snapshot_header.boot;c.sequence=0;c.op=job.op;c.value=job.value;c.schema=job.schema;c.argument=job.argument;c.light=job.light;
    peer().command_header={gateway_mac_,gateway_epoch_,++control_seq_,0,1,CONTROL_VERSION};
    auto raw=encode_control(c);
    if(!seal(peer().snapshot_header.version==ASSOCIATED_VERSION?peer().association.down:down_key_,peer().command_header,raw.data(),raw.size(),peer().command_packet)){n.status("Encryption failed");peer().active_command=Operation::None;return;}
    peer().command_attempts=0;peer().command_started=job.at;peer().command_due=now;
  }
  if(int32_t(now-peer().command_due)<0)return;
  if(peer().command_attempts>=3||uint32_t(now-peer().command_started)>30000u){n.status("Command unconfirmed");peer().command_packet.clear();peer().active_command=Operation::None;return;}
  if(!tx_.ready(radio_))return;
  if(!budget_.reserve(now,peer().command_packet.size())){n.status("Duty budget exhausted");peer().command_packet.clear();peer().active_command=Operation::None;return;}
  if(!tx_.start(radio_,peer().command_packet)){peer().command_due=now+100;return;}
  ++peer().command_attempts;n.status("Awaiting immediate confirmation");
  ++tx_started_;tx_kind_=TxKind::Command;tx_peer_=selected_;tx_seq_=peer().command_header.seq;finish_tx();
}
void LoraApiGateway::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Proxy 0.6.0-alpha9: virtual TCP %u, dynamic registry (up to 8 nodes), mDNS %s; duty budget %u ms/h",base_port_,mdns_discovery_?"enabled":"disabled",unsigned(budget_.limit_ms));ESP_LOGCONFIG(TAG,"TX backend: %s; durable airtime and snapshot watermark",lora_api_wire::RadioTx::mode());ESP_LOGCONFIG(TAG,"Radio discovery: %s; mode %s; network %s; strict association %s",discovery_enabled_?"enabled":"disabled",scan_discovery_?"SCAN":"RENDEZVOUS",network_.c_str(),(require_association_||scan_discovery_)?"yes":"no");}
void LoraApiGateway::close_node(unsigned node){for(auto &c:clients_)if(c->index==node)c->dead=true;}
// Cooperative ESPHome loop: LAN clients, then radio scheduling and dirty-state fan-out.
// Native async is used when available; the legacy driver still blocks during airtime.
void LoraApiGateway::loop(){
  if(is_failed())return;
  finish_tx();
  const auto now=millis();
  if(!tx_.busy())budget_.refresh(now);
  for(unsigned i=0;i<nodes_.size();i++){
    selected_=i;if(peer().candidate.valid&&uint32_t(now-peer().offer_created)>10000u){peer().candidate={};peer().offer_pending=false;}auto &n=nodes_[i];n.expire(now);n.command_rtt.expire(now);if(!n.online){close_node(i);n.power.received=false;n.interval.received=false;if(peer().queued!=lora_api_wire::Operation::None){peer().queued=lora_api_wire::Operation::None;n.status("Node offline");}}
    if(listeners_[i]<0) continue;
    int fd=::accept(listeners_[i],nullptr,nullptr);
    if(fd<0) continue;
    if(!n.online||clients_.size()>=MAX_CLIENTS||std::count_if(clients_.begin(),clients_.end(),[i](const auto &c){return c->index==i&&!c->dead;})>=4||!nonblock(fd)){::close(fd);continue;}
    clients_.push_back(std::make_unique<Client>(fd,i,now));
  }
  update_mdns(now);
  for(auto &c:clients_)c->pump(nodes_[c->index],context_,now,*this);
  if(rx_guard_active_&&lora_api_wire::deadline_reached(now,rx_guard_until_))rx_guard_active_=false;
  if(!survey_owned_&&!pump_channel(now)&&!rx_guard_active_){
    const auto started=tx_started_;
    // One half-duplex radio, round-robin peers within each priority class.
    // ACKs first, then join offers, then commands. Never use another peer's keys or buffers.
    for(unsigned phase=0;phase<3&&!tx_.busy()&&tx_started_==started;++phase){
      for(unsigned j=0;j<MAX_NODES&&!tx_.busy()&&tx_started_==started;++j){
        selected_=(next_peer_+j)%MAX_NODES;
        if(phase==0)pump_response(millis());
        else if(phase==1&&(scan_discovery_||active_phy_==lora_api_wire::Phy{})&&!channel_trial_)pump_join(millis());
        else if(phase==2&&can_schedule_command())pump_command(millis());
      }
    }
    if(tx_started_==started&&!tx_.busy())pump_restart_announcement(millis());
    next_peer_=(next_peer_+1)%MAX_NODES;
  }
  selected_=0;
  for(auto &n:nodes_) {
    if(n.immediate&&n.command_rtt.dirty){n.command_rtt.dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(n.command_rtt));}
    if(n.immediate&&n.airtime){for(auto *e:{&n.airtime_used,&n.airtime_limit,&n.airtime_wait,&n.airtime_override})if(e->dirty){e->dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(*e));}}
    if(n.bidirectional&&n.command_dirty){n.command_dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(command_state(n));}
    if(n.bidirectional)for(auto *e:{&n.power,&n.interval})if(e->dirty){e->dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(number_state(*e));}
    for(auto &e:n.sensors) {
      if(e.kind==lora_api_wire::EntityKind::Button){e.dirty=false;continue;}
      if(!e.dirty) continue;
      e.dirty=false;
      if(e.kind==lora_api_wire::EntityKind::Cover&&!cover_available(e)){close_node(unsigned(&n-nodes_.data()));continue;}
      for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(e));
    }
  }
  clients_.erase(std::remove_if(clients_.begin(),clients_.end(),[](const auto &c){return c->dead;}),clients_.end());
}
}
