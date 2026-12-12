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
constexpr size_t MAX_CLIENTS=4, MAX_RX=4096, MAX_TX=8192, MAX_FRAME=2048;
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
          if(!result.valid){dead=true;break;}if(n.bidirectional && (m.type==51||m.type==62))gateway.queue_command(m);send_messages(result.replies);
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
LoraApiGateway::LoraApiGateway()=default;
LoraApiGateway::~LoraApiGateway(){clients_.clear();for(int fd:listeners_)if(fd>=0)::close(fd);}
// The physical ESPHome API remains on 6053; this listener serves the virtual node only.
void LoraApiGateway::setup(){
  if(std::all_of(key_.begin(),key_.end(),[](uint8_t v){return v==0;})){mark_failed();return;}context_.set_psk(key_.data());
  if(!replay_.restore()||!budget_.restore("lap_gw_air",millis())){ESP_LOGE(TAG,"Cannot restore durable radio state");mark_failed();return;}
  ESP_LOGI(TAG,"Restored airtime debt: %u ms",unsigned(budget_.used));
  auto &n=nodes_[0];n.port=base_port_;n.timeout_ms=420000;
  int fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);int one=1;
  sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(n.port);addr.sin_addr.s_addr=htonl(INADDR_ANY);
  if(fd<0||!nonblock(fd)||::setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one))<0||::bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0||::listen(fd,3)<0){if(fd>=0)::close(fd);ESP_LOGE(TAG,"Cannot listen on %u",n.port);mark_failed();return;}
  if(radio_&&radio_->is_ready()&&esp_read_mac(gateway_mac_.data(),ESP_MAC_WIFI_STA)==ESP_OK&&lora_api_wire::reserve_epoch("lap_gateway",gateway_epoch_)&&lora_api_wire::control_key(radio_key_,gateway_mac_,true,down_key_))control_ready_=true;
  if(radio_&&!control_ready_)ESP_LOGE(TAG,"Control unavailable: cannot reserve gateway epoch/key");
  restore_channel_preference();
  init_controls(n);
  listeners_[0]=fd;ESP_LOGI(TAG,"Waiting for authenticated LoRa node on TCP %u",n.port);
}
// Receive path: parse, authenticate, reassemble, validate schema, publish cached state.
// Radio operations are scheduled later in loop(), outside the packet callback.
void LoraApiGateway::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
  finish_tx();
  if(is_failed())return;
  using namespace lora_api_wire;
  Header h; lora_api_wire::Bytes plain,joined;
  if(!parse_header(packet,h))return;
  uint32_t now=millis();
  if(h.version==CONTROL_VERSION){receive_receipt(packet,now);return;}
  if(h.version==DISCOVERY_VERSION){receive_join(packet,now);return;}
  if(discovery_window_)return;
  if(channel_switch_ready_)return;
  if(h.version==ASSOCIATED_VERSION){if(!association_.node_matches(h)||!unseal(association_.data,packet,h,plain))return;}
  else if(h.version!=1||require_association_||scan_discovery_||association_.valid||!unseal(radio_key_,packet,h,plain))return;
  // Duplicate final fragment of an already accepted snapshot: repeat the identical sealed response.
  if(control_ready_&&h.version==snapshot_header_.version&&h.index+1==h.count&&same_message(h,snapshot_header_)&&!response_packet_.empty()&&uint32_t(now-nodes_[0].last_rx)<30000u){
    if(!response_confirmed_&&attempts_<5){response_pending_=true;response_due_=now+250;}return;
  }
  if(!replay_.allows(h)||!assembly_.accept(h,plain,now,joined))return;
  Snapshot snap;bool modern=false;
  if(is_compact(joined)){if(h.mac!=snapshot_header_.mac||h.boot!=snapshot_header_.boot||!decode_values(joined,descriptor_,snap)){ESP_LOGD(TAG,"Compact update without matching descriptor; waiting for full snapshot");return;}modern=true;}
  else if(!decode_snapshot(joined,snap,modern))return;
  modern=modern&&control_ready_;
  auto &n=nodes_[0];std::vector<Entity> proposed;std::set<uint32_t> keys;
  for(const auto &f:snap.fields){Entity e;e.id=f.id;e.name=f.name;e.unit=f.unit;e.device_class=f.cls;e.key=entity_key(f.id);e.decimals=f.decimals;e.timeout_ms=n.timeout_ms;if(!e.key||!keys.insert(e.key).second)return;proposed.push_back(std::move(e));}
  if(modern){for(const char *id:{"proxy_tx_power","proxy_tx_interval","proxy_request_snapshot","proxy_command_status","proxy_ping","proxy_command_rtt"})if(!keys.insert(entity_key(id)).second){ESP_LOGW(TAG,"Reserved control ID collision");return;}}
  append_link_diagnostics(proposed,keys,modern);
  if(!replay_.commit(h)){ESP_LOGE(TAG,"Cannot commit snapshot replay watermark; state rejected");return;}
  // Reconnect only when the advertised entity schema changes; keep entity IDs stable.
  bool schema=n.bidirectional!=modern||n.name!=snap.name||n.friendly!=snap.friendly||n.sensors.size()!=proposed.size();
  if(!schema)for(size_t i=0;i<proposed.size();i++){auto &a=n.sensors[i];auto &b=proposed[i];if(a.id!=b.id||a.name!=b.name||a.unit!=b.unit||a.device_class!=b.device_class||a.decimals!=b.decimals||a.diagnostic!=b.diagnostic){schema=true;break;}}
  if(schema){close_node(0);n.bidirectional=modern;n.sensors=std::move(proposed);n.name=snap.name;n.friendly=snap.friendly;
    char compact[13],pretty[18];const auto &b=h.mac;
    std::snprintf(compact,sizeof(compact),"%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5]);
    std::snprintf(pretty,sizeof(pretty),"%02X:%02X:%02X:%02X:%02X:%02X",b[0],b[1],b[2],b[3],b[4],b[5]);n.mac=pretty;n.compact_mac=compact;
    ESP_LOGI(TAG,"Discovered %s MAC=%s %u entities",n.name.c_str(),n.mac.c_str(),unsigned(n.sensors.size()));}
  for(size_t i=0;i<snap.fields.size();i++)n.receive(i,snap.fields[i].value,now);
  n.receive(snap.fields.size(),rssi,now);n.receive(snap.fields.size()+1,snr,now);
  if(modern){
    if(snapshot_header_.boot!=h.boot){clear_commands();receipt_state_seq_=0;n.command_rtt.received=false;n.command_rtt.dirty=true;if(n.immediate)close_node(0);n.immediate=false;n.max_power=10;n.hardware_max=10;n.radio_profile=0;n.power.received=false;n.interval.received=false;n.power.dirty=true;n.interval.dirty=true;queued_=Operation::None;n.status("Idle (new node session)");}
    if(!is_compact(joined))descriptor_=snap;
    for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
    snapshot_header_=h;prepare_response(h,now);
  }else{clear_commands();n.immediate=false;n.max_power=10;n.hardware_max=10;n.radio_profile=0;response_packet_.clear();response_pending_=false;queued_=inflight_=Operation::None;descriptor_={};}
  rssi_=rssi;snr_=snr;ESP_LOGD(TAG,"Accepted snapshot %u RSSI %.1f SNR %.1f",unsigned(h.seq),rssi,snr);
}
// Only a fresh, session-key authenticated confirmation activates an association.
// A replayed request may solicit an offer, but cannot enroll without knowing the
// new gateway challenge. Keep the candidate separate from the active session.
void LoraApiGateway::receive_join(const lora_api_wire::Bytes &packet,uint32_t now){
 using namespace lora_api_wire;
 if(!discovery_enabled_||!control_ready_||(!scan_discovery_&&!discovery_window_&&active_channel_!=BOOTSTRAP_KHZ)||channel_trial_)return;
 Header h;Key k; lora_api_wire::Bytes raw;JoinMessage m;
 if(!parse_header(packet,h)||h.version!=DISCOVERY_VERSION||h.count!=1||!replay_.can_pair(h))return;
 if(association_.valid&&(h.mac!=association_.request.mac||h.boot<association_.request.boot))return;
 if(candidate_.valid&&uint32_t(now-offer_created_)<=10000u&&candidate_.node_matches(h)&&
    unseal(candidate_.up,packet,h,raw)&&decode_join(raw,m)&&m.kind==JoinKind::Confirm&&
    m.network==network_&&m.scan==scan_discovery_&&m.profile.frequency==(scan_discovery_?active_channel_*1000u:868300000u)&&refers_to(m,candidate_.offer)&&h.seq>candidate_.request.seq){
  // Only a completed authenticated join, not a replayed request, can move
  // the single-node network back to rendezvous from a discovery window.
  if(discovery_window_){
    discovery_window_=false;active_channel_=BOOTSTRAP_KHZ;
    auto_apply_pending_=preferred_channel_!=BOOTSTRAP_KHZ;
    migration_status_="Node rejoined on bootstrap";
  }
  association_=candidate_;candidate_={};offer_pending_=false;
  clear_commands();response_pending_=false;response_packet_.clear();inflight_=queued_=Operation::None;
  auto &n=nodes_[0];n.immediate=false;n.power.received=false;n.interval.received=false;n.status("Awaiting associated snapshot");
  n.online=false;close_node(0);descriptor_={};snapshot_header_={};assembly_={};receipt_state_seq_=0;
  ESP_LOGI(TAG,"LoRa association confirmed, node epoch %u",unsigned(h.boot));return;
 }
 if(!discovery_key(radio_key_,h.mac,false,k)||!unseal(k,packet,h,raw)||!decode_join(raw,m)||
    m.kind!=JoinKind::Request||m.network!=network_||m.scan!=scan_discovery_||m.profile.frequency!=(scan_discovery_?active_channel_*1000u:868300000u))return;
 if(association_.valid&&h.boot==association_.request.boot&&h.seq<=association_.request.seq)return;
 if(candidate_.valid&&uint32_t(now-offer_created_)<=10000u){
  // Do not let a competing/replayed request overwrite a live challenge.
  if(h.mac!=candidate_.request.mac||h.boot<candidate_.request.boot||
      (h.boot==candidate_.request.boot&&h.seq<candidate_.request.seq))return;
  if(same_message(h,candidate_.request)){offer_pending_=true;offer_due_=now+250;return;}
 }
 if(control_seq_==UINT32_MAX){control_ready_=false;return;}
 Header offer{gateway_mac_,gateway_epoch_,++control_seq_,0,1,DISCOVERY_VERSION};
 if(!candidate_.derive(radio_key_,h,offer,network_))return;
 JoinMessage response;response.kind=JoinKind::Offer;response.network=network_;
 response.target=h.mac;response.epoch=h.boot;response.sequence=h.seq;
 response.scan=scan_discovery_;if(response.scan)response.profile.frequency=active_channel_*1000u;raw=encode_join(response);
 offer_packet_.clear();if(!discovery_key(radio_key_,gateway_mac_,true,k)||!seal(k,offer,raw.data(),raw.size(),offer_packet_)){candidate_={};return;}
 offer_created_=now;offer_due_=now+250;offer_pending_=true;
 ESP_LOGD(TAG,"Authenticated join request; mode %s, channel %u kHz",scan_discovery_?"SCAN":"RENDEZVOUS",unsigned(scan_discovery_?active_channel_:BOOTSTRAP_KHZ));
}
void LoraApiGateway::pump_join(uint32_t now){
 if(candidate_.valid&&uint32_t(now-offer_created_)>10000u){candidate_={};offer_pending_=false;}
 if(!offer_pending_||tx_.busy()||int32_t(now-offer_due_)<0||response_pending_||
    (assembly_.bound&&!assembly_.finished&&uint32_t(now-assembly_.last)<10000u))return;
 if(!tx_.ready(radio_))return;
 if(!budget_.reserve(now,offer_packet_.size())){offer_pending_=false;return;}
 if(tx_.start(radio_,offer_packet_)){offer_pending_=false;tx_kind_=TxKind::JoinOffer;finish_tx();}
 else offer_due_=now+100;
}
void LoraApiGateway::restore_channel_preference(){
 using namespace lora_api_wire;
 nvs_handle_t h;uint32_t value=BOOTSTRAP_KHZ;
 if(nvs_open("lap_channel",NVS_READONLY,&h)==ESP_OK){
  if(nvs_get_u32(h,"preferred",&value)==ESP_OK&&channel_allowed(value,channel_mask_))preferred_channel_=value;
  nvs_close(h);
 }
 auto_apply_pending_=preferred_channel_!=BOOTSTRAP_KHZ;
 // A scanning client searches the saved operating channel; no rendezvous windows.
 if(scan_discovery_&&auto_apply_pending_){
  if(tune_channel(radio_,preferred_channel_)){active_channel_=preferred_channel_;auto_apply_pending_=false;migration_status_="Saved scan channel active; awaiting node";}
  else {auto_apply_pending_=false;migration_status_="Saved channel retune failed; bootstrap active";}
 }
 // Rendezvous mode starts on bootstrap, then migrates only after
 // authenticated telemetry and a valid receipt.
 if(auto_apply_pending_)migration_status_="Bootstrap; saved channel awaits association";
}
bool LoraApiGateway::save_channel_preference(uint32_t khz){
 nvs_handle_t h;if(nvs_open("lap_channel",NVS_READWRITE,&h)!=ESP_OK)return false;
 auto e=nvs_set_u32(h,"preferred",khz);if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);
 if(e==ESP_OK)preferred_channel_=khz;
 return e==ESP_OK;
}
bool LoraApiGateway::request_channel(uint32_t khz){
 using namespace lora_api_wire;
 if(!channel_allowed(khz,channel_mask_)){migration_status_="Channel not in qualified plan";return false;}
 if(migrating()){return false;}
 if(discovery_window_&&candidate_.valid){migration_status_="Node joining; retry after association";return false;}
 if(khz==active_channel_){auto_apply_pending_=false;migration_status_=save_channel_preference(khz)?"Channel already active":"Channel active; preference save failed";return true;}
 if(!radio_associated()||!nodes_[0].immediate||!control_ready_){migration_status_="Associated node required";return false;}
 if(!commands_.empty()||!command_packet_.empty()){migration_status_="Command queue busy; retry";return false;}
 auto_apply_pending_=false;previous_channel_=active_channel_;requested_channel_=khz;channel_deadline_=millis()+MIGRATION_TRIAL_MS;
 commands_.push_back({Operation::Frequency,int32_t(khz),millis()});migration_status_="Preparing channel change";return true;
}
// Retune only after an authenticated receipt. The node independently retunes
// after sending that receipt, then originates a fresh full descriptor.
// Rendezvous recovery uses bootstrap; scanning recovery uses the last pre-trial
// operating channel. Both must reauthenticate before accepting data.
bool LoraApiGateway::pump_channel(uint32_t now){
 using namespace lora_api_wire;
 if(requested_channel_&&deadline_reached(now,channel_deadline_))channel_recover_=true;
 if(!scan_discovery_&&!requested_channel_&&active_channel_!=BOOTSTRAP_KHZ&&(!nodes_[0].online||uint32_t(now-nodes_[0].last_rx)>nodes_[0].timeout_ms))channel_recover_=true;
 if(channel_recover_){
  if(!tx_.ready(radio_))return true;
  const uint32_t recovery=scan_discovery_?previous_channel_:BOOTSTRAP_KHZ;
  const bool restore_previous=!scan_discovery_&&preferred_channel_!=BOOTSTRAP_KHZ&&requested_channel_!=preferred_channel_;
  if(!tune_channel(radio_,recovery)){migration_status_="Recovery retune failed";return true;}
  active_channel_=recovery;requested_channel_=0;channel_trial_=channel_switch_ready_=channel_recover_=discovery_window_=false;auto_apply_pending_=restore_previous;
  association_={};candidate_={};offer_pending_=false;clear_commands();response_pending_=false;response_packet_.clear();assembly_={};
  nodes_[0].online=false;close_node(0);migration_status_=scan_discovery_?"Recovered on previous channel; waiting for node":"Recovered on bootstrap; waiting for node";
  ESP_LOGW(TAG,"Channel migration/recovery: tuned %u kHz",unsigned(recovery));return true;
 }
 // One radio is shared by the operating and rendezvous channels. Short
 // windows are opportunistic; ACKs, fragments and queued commands take priority.
 if(discovery_window_){
  if(candidate_.valid&&uint32_t(now-offer_created_)>10000u){candidate_={};offer_pending_=false;}
  if(!candidate_.valid&&(deadline_reached(now,window_end_)||!commands_.empty())){
   if(!tx_.ready(radio_))return true;
   if(!tune_channel(radio_,active_channel_)){channel_recover_=true;return true;}
   discovery_window_=false;next_window_=now+17000;return true;
  }
  pump_join(now);return true;
 }
 if(!channel_switch_ready_){
  if(auto_apply_pending_&&radio_associated()&&nodes_[0].immediate&&response_confirmed_&&!migrating()&&commands_.empty()&&command_packet_.empty()){
    auto_apply_pending_=false;request_channel(preferred_channel_);
  }
  if(!scan_discovery_&&!migrating()&&active_channel_!=BOOTSTRAP_KHZ&&deadline_reached(now,next_window_)&&
     !response_pending_&&(response_packet_.empty()||response_confirmed_||deadline_reached(now,response_due_))&&commands_.empty()&&command_packet_.empty()&&
     (!assembly_.bound||assembly_.finished||uint32_t(now-assembly_.last)>=10000u)&&tx_.ready(radio_)){
    if(!tune_channel(radio_,BOOTSTRAP_KHZ)){channel_recover_=true;return true;}
    discovery_window_=true;window_end_=now+2500;return true;
  }
  return false;
 }
 if(!deadline_reached(now,switch_due_)||!tx_.ready(radio_))return true;
 if(!tune_channel(radio_,requested_channel_)){channel_recover_=true;return true;}
 active_channel_=requested_channel_;next_window_=now+17000;channel_switch_ready_=false;channel_trial_=true;channel_deadline_=now+MIGRATION_TRIAL_MS;
 response_pending_=false;response_packet_.clear();assembly_={};migration_status_="Verifying new channel";
 ESP_LOGI(TAG,"Testing operating channel %u kHz",unsigned(active_channel_));return true;
}
void LoraApiGateway::queue_command(const protocol::Message &m){
  using namespace lora_api_wire;
  uint32_t key=0;float value=0;auto &n=nodes_[0];
  if(!control_ready_||!n.online||!n.bidirectional||!n.power.received||!parse_command(m,key,value))return;
  if(migrating()){n.status("Network migration in progress");return;}
  Operation op=Operation::None;
  if(m.type==51&&key==n.power.key)op=Operation::Power;
  if(m.type==51&&key==n.interval.key)op=Operation::Interval;
  if(m.type==62&&key==entity_key("proxy_request_snapshot"))op=Operation::Snapshot;
  if(m.type==62&&n.immediate&&key==entity_key("proxy_ping"))op=Operation::Ping;
  if(op==Operation::None)return;
  if(value<-3||value>600||std::floor(value)!=value||!valid_operation(op,int32_t(value))||(op==Operation::Power&&value>n.max_power)){n.status("Invalid command");n.power.dirty=true;n.interval.dirty=true;return;}
  if(n.immediate){
    // FIFO, bounded; never replace an in-flight authenticated command.
    if(commands_.size()>=4){n.status("Command queue full");return;}
    commands_.push_back({op,int32_t(value),millis()});n.status("Queued: immediate");return;
  }
  if(queued_!=Operation::None|| (inflight_!=Operation::None&&!response_confirmed_)){ESP_LOGW(TAG,"Command busy; retry after confirmation");return;}
  queued_=op;queued_value_=int32_t(value);queued_at_=millis();n.status("Queued: next uplink");
  ESP_LOGI(TAG,"Queued command %u value %d for next snapshot",unsigned(op),int(queued_value_));
}
// Snapshot ACK has its own slot; legacy nodes can still receive a piggybacked command.
void LoraApiGateway::prepare_response(const lora_api_wire::Header &h,uint32_t now){
  using namespace lora_api_wire;
  if(inflight_!=Operation::None&&!response_confirmed_){ESP_LOGW(TAG,"Previous command unconfirmed");nodes_[0].status("Unconfirmed");}
  inflight_=Operation::None;response_packet_.clear();response_pending_=false;response_confirmed_=false;attempts_=0;
  if(control_seq_==UINT32_MAX){control_ready_=false;return;}
  Control c;c.target=h.mac;c.epoch=h.boot;c.sequence=h.seq;
  if(queued_!=Operation::None&&uint32_t(now-queued_at_)<=660000u){c.op=queued_;c.value=queued_value_;inflight_=queued_;nodes_[0].status("Awaiting confirmation");}
  if(queued_!=Operation::None&&c.op==Operation::None)nodes_[0].status("Expired");
  queued_=Operation::None;
  response_header_={gateway_mac_,gateway_epoch_,++control_seq_,0,1,CONTROL_VERSION};
  auto b=encode_control(c);
  if(!seal(snapshot_header_.version==ASSOCIATED_VERSION?association_.down:down_key_,response_header_,b.data(),b.size(),response_packet_)){if(inflight_!=Operation::None)nodes_[0].status("Encryption failed");inflight_=Operation::None;return;}
  response_due_=now+250;response_pending_=true;
}
void LoraApiGateway::receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now){
  using namespace lora_api_wire;
  Header h;Key k; lora_api_wire::Bytes b;Receipt r;
  if(!control_ready_||!nodes_[0].bidirectional||!parse_header(packet,h)||h.version!=CONTROL_VERSION||h.count!=1||h.mac!=snapshot_header_.mac||h.boot!=snapshot_header_.boot)return;
  if(snapshot_header_.version==ASSOCIATED_VERSION){if(!association_.node_matches(h))return;k=association_.up;}
  else if(!control_key(radio_key_,h.mac,false,k))return;
  if(!unseal(k,packet,h,b)||!decode_receipt(b,r))return;
  if(r.target!=gateway_mac_||!nodes_[0].online)return;
  const bool command=!command_packet_.empty()&&r.epoch==command_header_.boot&&r.sequence==command_header_.seq;
  const bool ack=!response_packet_.empty()&&!response_confirmed_&&r.epoch==response_header_.boot&&r.sequence==response_header_.seq;
  if(!command&&!ack)return;
  if(ack){response_confirmed_=true;response_pending_=false;}
  auto &n=nodes_[0];
  // Authenticated capabilities are session-local; reconnect API clients to refresh number bounds.
  if(n.immediate!=r.immediate||n.max_power!=r.max_power||n.hardware_max!=r.hardware_max||n.radio_profile!=r.profile){
    n.immediate=r.immediate;n.max_power=r.max_power;n.hardware_max=r.hardware_max;n.radio_profile=r.profile;
    if(r.immediate)ESP_LOGI(TAG,"Node capabilities: effective TX -3..%d dBm, declared hardware max %u dBm, policy %u",int(r.max_power),unsigned(r.hardware_max),unsigned(r.profile));
    close_node(0);
  }
  // An older cached ACK may arrive after a newer command receipt. Do not roll back displayed state.
  if(h.seq>receipt_state_seq_){
  receipt_state_seq_=h.seq;
  n.power.receive(r.power,now);n.interval.receive(r.interval,now);
  n.timeout_ms=std::max<uint32_t>(420000u,2*r.interval*1000u+60000u);for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
  n.power.dirty=true;n.interval.dirty=true;
  if(n.sensors.size()>=2){n.sensors[n.sensors.size()-2].receive(r.rssi,now);n.sensors[n.sensors.size()-1].receive(r.snr,now);}
  }
  if(command){
    if(active_command_==Operation::Frequency&&requested_channel_){
      if(r.status){requested_channel_=0;migration_status_="Node rejected channel";}
      else{channel_switch_ready_=true;switch_due_=now+250;migration_status_="Node accepted; retuning";}
    }
    char status[96];std::snprintf(status,sizeof(status),"%s; %u ms; %u attempts",r.status?"Rejected":"Confirmed",unsigned(now-command_started_),command_attempts_);
    n.command_rtt.receive(float(now-command_started_),now);n.status(status);ESP_LOGI(TAG,"Immediate command %u %s; TX %d dBm, interval %u s",unsigned(active_command_),status,int(r.power),unsigned(r.interval));
    command_packet_.clear();active_command_=Operation::None;return;
  }
  if(inflight_!=Operation::None){n.status(r.status?"Rejected":"Confirmed");ESP_LOGI(TAG,"Command %u result %s; TX %d dBm, interval %u s",unsigned(inflight_),r.status?"rejected":"confirmed",int(r.power),unsigned(r.interval));}
  else ESP_LOGD(TAG,"Snapshot ACK confirmed; downlink RSSI %.1f SNR %.1f",r.rssi,r.snr);
  inflight_=Operation::None;
  if(channel_trial_&&ack){channel_trial_=false;requested_channel_=0;migration_status_=save_channel_preference(active_channel_)?"Operating channel verified":"Operating channel verified; preference save failed";ESP_LOGI(TAG,"Operating channel verified: %u kHz",unsigned(active_channel_));}
}
// The timer starts at TX completion. Ignore completions from a superseded slot.
void LoraApiGateway::finish_tx(){
  int result;if(!tx_.take(result))return;
  const auto kind=tx_kind_;tx_kind_=TxKind::None;
  if(kind==TxKind::JoinOffer){ESP_LOGD(TAG,"Join offer radio result %d",result);}
  else if(kind==TxKind::Response&&tx_seq_==response_header_.seq){
    ESP_LOGD(TAG,"Downlink %u attempt %u result %d",unsigned(tx_seq_),attempts_,result);
    if(channel_trial_)ESP_LOGD(TAG,"Trial ACK TX %u kHz, %u bytes, elapsed %u ms, result %d",unsigned(active_channel_),unsigned(response_packet_.size()),unsigned(millis()-trial_tx_started_),result);
    response_pending_=!response_confirmed_&&attempts_<3;response_due_=millis()+2500+lora_api_wire::retry_jitter(gateway_mac_,gateway_epoch_,tx_seq_,attempts_);
  }else if(kind==TxKind::Command&&tx_seq_==command_header_.seq){
    ESP_LOGD(TAG,"Immediate downlink %u attempt %u result %d",unsigned(tx_seq_),command_attempts_,result);
    command_due_=millis()+1500u+command_attempts_*350u+lora_api_wire::retry_jitter(gateway_mac_,gateway_epoch_,tx_seq_,command_attempts_);
  }
}
void LoraApiGateway::pump_response(uint32_t now){
  if(tx_.busy())return;
  if(!response_pending_){if(inflight_!=lora_api_wire::Operation::None&&!response_confirmed_&&uint32_t(now-response_due_)<0x80000000u){ESP_LOGW(TAG,"Command unconfirmed after retries");nodes_[0].status("Unconfirmed");inflight_=lora_api_wire::Operation::None;}return;}
  if(int32_t(now-response_due_)<0)return;
  if(!nodes_[0].online||!radio_||attempts_>=5||uint32_t(now-nodes_[0].last_rx)>30000u){response_pending_=false;if(inflight_!=lora_api_wire::Operation::None)nodes_[0].status("Unconfirmed");inflight_=lora_api_wire::Operation::None;return;}
  if(!tx_.ready(radio_))return;
  if(!budget_.reserve(now,response_packet_.size())){response_pending_=false;if(inflight_!=lora_api_wire::Operation::None)nodes_[0].status("Duty budget exhausted");inflight_=lora_api_wire::Operation::None;ESP_LOGW(TAG,"Downlink duty budget exhausted");return;}
  trial_tx_started_=millis();
  if(!tx_.start(radio_,response_packet_)){response_due_=now+100;return;}
  ++attempts_;tx_kind_=TxKind::Response;tx_seq_=response_header_.seq;finish_tx();
}
void LoraApiGateway::clear_commands(){commands_.clear();command_packet_.clear();active_command_=lora_api_wire::Operation::None;}
void LoraApiGateway::pump_command(uint32_t now){
  using namespace lora_api_wire;
  auto &n=nodes_[0];
  if(!n.online||!n.immediate||!control_ready_||!radio_){if(!commands_.empty()||!command_packet_.empty())n.status("Node unavailable");clear_commands();return;}
  if(tx_.busy())return;
  // ACKs and an active fragmented uplink have priority. SX1262 is half duplex.
  if(response_pending_||(!response_packet_.empty()&&!response_confirmed_&&int32_t(now-response_due_)<0)||
     (assembly_.bound&&!assembly_.finished&&uint32_t(now-assembly_.last)<10000u))return;
  if(command_packet_.empty()){
    while(!commands_.empty()&&uint32_t(now-commands_.front().at)>30000u){commands_.pop_front();n.status("Command expired");}
    if(commands_.empty())return;
    if(control_seq_==UINT32_MAX){control_ready_=false;clear_commands();return;}
    auto job=commands_.front();commands_.pop_front();active_command_=job.op;
    Control c;c.target=snapshot_header_.mac;c.epoch=snapshot_header_.boot;c.sequence=0;c.op=job.op;c.value=job.value;
    command_header_={gateway_mac_,gateway_epoch_,++control_seq_,0,1,CONTROL_VERSION};
    auto raw=encode_control(c);
    if(!seal(snapshot_header_.version==ASSOCIATED_VERSION?association_.down:down_key_,command_header_,raw.data(),raw.size(),command_packet_)){n.status("Encryption failed");active_command_=Operation::None;return;}
    command_attempts_=0;command_started_=job.at;command_due_=now;
  }
  if(int32_t(now-command_due_)<0)return;
  if(command_attempts_>=3||uint32_t(now-command_started_)>30000u){n.status("Command unconfirmed");command_packet_.clear();active_command_=Operation::None;return;}
  if(!tx_.ready(radio_))return;
  if(!budget_.reserve(now,command_packet_.size())){n.status("Duty budget exhausted");command_packet_.clear();active_command_=Operation::None;return;}
  if(!tx_.start(radio_,command_packet_)){command_due_=now+100;return;}
  ++command_attempts_;n.status("Awaiting immediate confirmation");
  tx_kind_=TxKind::Command;tx_seq_=command_header_.seq;finish_tx();
}
void LoraApiGateway::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Proxy 0.5.1-rc1-fix1: virtual TCP %u, dynamic sensor registry, mDNS %s; duty budget %u ms/h",base_port_,mdns_discovery_?"enabled":"disabled",unsigned(budget_.limit_ms));ESP_LOGCONFIG(TAG,"TX backend: %s; durable airtime and snapshot watermark",lora_api_wire::RadioTx::mode());ESP_LOGCONFIG(TAG,"Radio discovery: %s; mode %s; network %s; strict association %s",discovery_enabled_?"enabled":"disabled",scan_discovery_?"SCAN":"RENDEZVOUS",network_.c_str(),(require_association_||scan_discovery_)?"yes":"no");}
void LoraApiGateway::close_node(unsigned node){for(auto &c:clients_)if(c->index==node)c->dead=true;}
// Cooperative ESPHome loop: LAN clients, then radio scheduling and dirty-state fan-out.
// Native async is used when available; the legacy driver still blocks during airtime.
void LoraApiGateway::loop(){
  if(is_failed())return;
  finish_tx();
  const auto now=millis();
  for(unsigned i=0;i<nodes_.size();i++){
    auto &n=nodes_[i];n.expire(now);n.command_rtt.expire(now);if(!n.online){close_node(i);n.power.received=false;n.interval.received=false;if(queued_!=lora_api_wire::Operation::None){queued_=lora_api_wire::Operation::None;n.status("Node offline");}}
    if(listeners_[i]<0) continue;
    int fd=::accept(listeners_[i],nullptr,nullptr);
    if(fd<0) continue;
    if(!n.online||clients_.size()>=MAX_CLIENTS||!nonblock(fd)){::close(fd);continue;}
    clients_.push_back(std::make_unique<Client>(fd,i,now));
  }
  update_mdns(now);
  for(auto &c:clients_)c->pump(nodes_[c->index],context_,now,*this);
  if(!pump_channel(now)){
    pump_response(now);
    if((scan_discovery_||active_channel_==lora_api_wire::BOOTSTRAP_KHZ)&&!channel_trial_)pump_join(millis());
    if(!offer_pending_&&!channel_trial_)pump_command(millis());
  }
  for(auto &n:nodes_) {
    if(n.immediate&&n.command_rtt.dirty){n.command_rtt.dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(n.command_rtt));}
    if(n.bidirectional&&n.command_dirty){n.command_dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(command_state(n));}
    if(n.bidirectional)for(auto *e:{&n.power,&n.interval})if(e->dirty){e->dirty=false;for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(number_state(*e));}
    for(auto &e:n.sensors) {
      if(!e.dirty) continue;
      e.dirty=false;
      for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(e));
    }
  }
  clients_.erase(std::remove_if(clients_.begin(),clients_.end(),[](const auto &c){return c->dead;}),clients_.end());
}
}
