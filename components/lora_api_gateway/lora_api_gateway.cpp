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

namespace esphome::lora_api_gateway {
using namespace protocol;
static const char *const TAG="lora_api_gateway";
constexpr size_t MAX_CLIENTS=4, MAX_RX=4096, MAX_TX=8192, MAX_FRAME=2048;
static bool nonblock(int fd) {int f=::fcntl(fd,F_GETFL,0);return f>=0&&::fcntl(fd,F_SETFL,f|O_NONBLOCK)==0;}
static bool retryable(){return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR;}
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
void LoraApiGateway::setup(){
  if(std::all_of(key_.begin(),key_.end(),[](uint8_t v){return v==0;})){mark_failed();return;}context_.set_psk(key_.data());
  auto &n=nodes_[0];n.port=base_port_;n.timeout_ms=420000;
  int fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);int one=1;
  sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_port=htons(n.port);addr.sin_addr.s_addr=htonl(INADDR_ANY);
  if(fd<0||!nonblock(fd)||::setsockopt(fd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one))<0||::bind(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))<0||::listen(fd,3)<0){if(fd>=0)::close(fd);ESP_LOGE(TAG,"Cannot listen on %u",n.port);mark_failed();return;}
  if(radio_&&radio_->is_ready()&&esp_read_mac(gateway_mac_.data(),ESP_MAC_WIFI_STA)==ESP_OK&&lora_api_wire::reserve_epoch("lap_gateway",gateway_epoch_)&&lora_api_wire::control_key(radio_key_,gateway_mac_,true,down_key_))control_ready_=true;
  if(radio_&&!control_ready_)ESP_LOGE(TAG,"Control unavailable: cannot reserve gateway epoch/key");
  init_controls(n);
  listeners_[0]=fd;ESP_LOGI(TAG,"Waiting for authenticated LoRa node on TCP %u",n.port);
}
void LoraApiGateway::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
  if(is_failed())return;
  using namespace lora_api_wire;
  Header h; lora_api_wire::Bytes plain,joined;
  if(!parse_header(packet,h))return;
  uint32_t now=millis();
  if(h.version==CONTROL_VERSION){receive_receipt(packet,now);return;}
  if(!unseal(radio_key_,packet,h,plain))return;
  // Duplicate final fragment of an already accepted snapshot: repeat the identical sealed response.
  if(control_ready_&&h.index+1==h.count&&same_message(h,snapshot_header_)&&!response_packet_.empty()&&uint32_t(now-nodes_[0].last_rx)<30000u){
    if(!response_confirmed_&&attempts_<5){response_pending_=true;response_due_=now+250;}return;
  }
  if(!assembly_.accept(h,plain,now,joined))return;
  Snapshot snap;bool modern=false;
  if(is_compact(joined)){if(h.mac!=snapshot_header_.mac||h.boot!=snapshot_header_.boot||!decode_values(joined,descriptor_,snap)){ESP_LOGD(TAG,"Compact update without matching descriptor; waiting for full snapshot");return;}modern=true;}
  else if(!decode_snapshot(joined,snap,modern))return;
  modern=modern&&control_ready_;
  auto &n=nodes_[0];std::vector<Entity> proposed;std::set<uint32_t> keys;
  for(const auto &f:snap.fields){Entity e;e.id=f.id;e.name=f.name;e.unit=f.unit;e.device_class=f.cls;e.key=entity_key(f.id);e.decimals=f.decimals;e.timeout_ms=n.timeout_ms;if(!e.key||!keys.insert(e.key).second)return;proposed.push_back(std::move(e));}
  if(modern){for(const char *id:{"proxy_tx_power","proxy_tx_interval","proxy_request_snapshot","proxy_command_status"})if(!keys.insert(entity_key(id)).second){ESP_LOGW(TAG,"Reserved control ID collision");return;}}
  append_link_diagnostics(proposed,keys,modern);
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
    if(snapshot_header_.boot!=h.boot){n.power.received=false;n.interval.received=false;n.power.dirty=true;n.interval.dirty=true;queued_=Operation::None;n.status("Idle (new node session)");}
    if(!is_compact(joined))descriptor_=snap;
    for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
    snapshot_header_=h;prepare_response(h,now);
  }else{response_packet_.clear();response_pending_=false;queued_=inflight_=Operation::None;descriptor_={};}
  rssi_=rssi;snr_=snr;ESP_LOGD(TAG,"Accepted snapshot %u RSSI %.1f SNR %.1f",unsigned(h.seq),rssi,snr);
}
void LoraApiGateway::queue_command(const protocol::Message &m){
  using namespace lora_api_wire;
  uint32_t key=0;float value=0;auto &n=nodes_[0];
  if(!control_ready_||!n.online||!n.bidirectional||!parse_command(m,key,value))return;
  Operation op=Operation::None;
  if(m.type==51&&key==n.power.key)op=Operation::Power;
  if(m.type==51&&key==n.interval.key)op=Operation::Interval;
  if(m.type==62&&key==entity_key("proxy_request_snapshot"))op=Operation::Snapshot;
  if(op==Operation::None)return;
  if(value<-3||value>600||std::floor(value)!=value||!valid_operation(op,int32_t(value))){n.status("Invalid command");n.power.dirty=true;n.interval.dirty=true;return;}
  if(queued_!=Operation::None|| (inflight_!=Operation::None&&!response_confirmed_)){ESP_LOGW(TAG,"Command busy; retry after confirmation");return;}
  queued_=op;queued_value_=int32_t(value);queued_at_=millis();n.status("Queued: next uplink");
  ESP_LOGI(TAG,"Queued command %u value %d for next snapshot",unsigned(op),int(queued_value_));
}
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
  if(!seal(down_key_,response_header_,b.data(),b.size(),response_packet_)){if(inflight_!=Operation::None)nodes_[0].status("Encryption failed");inflight_=Operation::None;return;}
  response_due_=now+250;response_pending_=true;
}
void LoraApiGateway::receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now){
  using namespace lora_api_wire;
  Header h;Key k; lora_api_wire::Bytes b;Receipt r;
  if(!control_ready_||!nodes_[0].bidirectional||response_packet_.empty()||!parse_header(packet,h)||h.version!=CONTROL_VERSION||h.count!=1||h.mac!=snapshot_header_.mac||h.boot!=snapshot_header_.boot||!control_key(radio_key_,h.mac,false,k)||!unseal(k,packet,h,b)||!decode_receipt(b,r))return;
  if(r.target!=gateway_mac_||r.epoch!=response_header_.boot||r.sequence!=response_header_.seq||response_confirmed_||!nodes_[0].online)return;
  response_confirmed_=true;response_pending_=false;
  auto &n=nodes_[0];n.power.receive(r.power,now);n.interval.receive(r.interval,now);
  n.timeout_ms=std::max<uint32_t>(420000u,2*r.interval*1000u+60000u);for(auto &e:n.sensors)e.timeout_ms=n.timeout_ms;
  n.power.dirty=true;n.interval.dirty=true;
  if(n.sensors.size()>=2){n.sensors[n.sensors.size()-2].receive(r.rssi,now);n.sensors[n.sensors.size()-1].receive(r.snr,now);}
  if(inflight_!=Operation::None){n.status(r.status?"Rejected":"Confirmed");ESP_LOGI(TAG,"Command %u result %s; TX %d dBm, interval %u s",unsigned(inflight_),r.status?"rejected":"confirmed",int(r.power),unsigned(r.interval));}
  else ESP_LOGD(TAG,"Snapshot ACK confirmed; downlink RSSI %.1f SNR %.1f",r.rssi,r.snr);
  inflight_=Operation::None;
}
void LoraApiGateway::pump_response(uint32_t now){
  if(!response_pending_){if(inflight_!=lora_api_wire::Operation::None&&!response_confirmed_&&uint32_t(now-response_due_)<0x80000000u){ESP_LOGW(TAG,"Command unconfirmed after retries");nodes_[0].status("Unconfirmed");inflight_=lora_api_wire::Operation::None;}return;}
  if(int32_t(now-response_due_)<0)return;
  if(!nodes_[0].online||!radio_||attempts_>=5||uint32_t(now-nodes_[0].last_rx)>30000u){response_pending_=false;if(inflight_!=lora_api_wire::Operation::None)nodes_[0].status("Unconfirmed");inflight_=lora_api_wire::Operation::None;return;}
  if(!budget_.reserve(now,response_packet_.size())){response_pending_=false;if(inflight_!=lora_api_wire::Operation::None)nodes_[0].status("Duty budget exhausted");inflight_=lora_api_wire::Operation::None;ESP_LOGW(TAG,"Downlink duty budget exhausted");return;}
  ++attempts_;auto result=radio_->transmit_packet(response_packet_.data(),response_packet_.size());
  ESP_LOGD(TAG,"Downlink %u attempt %u result %d",unsigned(response_header_.seq),attempts_,int(result));
  response_pending_=!response_confirmed_&&attempts_<3;
  response_due_=millis()+2500;
}
void LoraApiGateway::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Proxy 0.4.0: virtual TCP %u, dynamic sensor registry, mDNS %s",base_port_,mdns_discovery_?"enabled":"disabled");}
void LoraApiGateway::close_node(unsigned node){for(auto &c:clients_)if(c->index==node)c->dead=true;}
void LoraApiGateway::loop(){
  const auto now=millis();
  for(unsigned i=0;i<nodes_.size();i++){
    auto &n=nodes_[i];n.expire(now);if(!n.online){close_node(i);n.power.received=false;n.interval.received=false;if(queued_!=lora_api_wire::Operation::None){queued_=lora_api_wire::Operation::None;n.status("Node offline");}}
    if(listeners_[i]<0) continue;
    int fd=::accept(listeners_[i],nullptr,nullptr);
    if(fd<0) continue;
    if(!n.online||clients_.size()>=MAX_CLIENTS||!nonblock(fd)){::close(fd);continue;}
    clients_.push_back(std::make_unique<Client>(fd,i,now));
  }
  update_mdns(now);
  for(auto &c:clients_)c->pump(nodes_[c->index],context_,now,*this);
  pump_response(now);
  for(auto &n:nodes_) {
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
