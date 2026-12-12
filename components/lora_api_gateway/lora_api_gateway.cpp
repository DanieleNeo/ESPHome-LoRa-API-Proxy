#include "lora_api_gateway.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include <esp_mac.h>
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
  void pump(Node &n,noise::NoiseContext &ctx,uint32_t now){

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
          if(!result.valid){dead=true;break;}send_messages(result.replies);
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
  listeners_[0]=fd;ESP_LOGI(TAG,"Waiting for authenticated LoRa node on TCP %u",n.port);
}
void LoraApiGateway::receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr){
  if(is_failed())return;
  lora_api_wire::Header h;lora_api_wire::Bytes plain,joined;
  if(!lora_api_wire::unseal(radio_key_,packet,h,plain))return;
  uint32_t now=millis();if(!assembly_.accept(h,plain,now,joined))return;
  lora_api_wire::Snapshot snap;if(!lora_api_wire::decode(joined,snap))return;
  auto &n=nodes_[0];std::vector<Entity> proposed;std::set<uint32_t> keys;
  for(const auto &f:snap.fields){Entity e;e.id=f.id;e.name=f.name;e.unit=f.unit;e.device_class=f.cls;e.key=entity_key(f.id);e.decimals=f.decimals;e.timeout_ms=420000;if(!e.key||!keys.insert(e.key).second)return;proposed.push_back(std::move(e));}
  append_link_diagnostics(proposed,keys);
  bool schema=n.name!=snap.name||n.friendly!=snap.friendly||n.sensors.size()!=proposed.size();
  if(!schema)for(size_t i=0;i<proposed.size();i++){auto &a=n.sensors[i];auto &b=proposed[i];if(a.id!=b.id||a.name!=b.name||a.unit!=b.unit||a.device_class!=b.device_class||a.decimals!=b.decimals||a.diagnostic!=b.diagnostic){schema=true;break;}}
  if(schema){close_node(0);n.sensors=std::move(proposed);n.name=snap.name;n.friendly=snap.friendly;
    char compact[13],pretty[18];const auto &b=h.mac;
    std::snprintf(compact,sizeof(compact),"%02x%02x%02x%02x%02x%02x",b[0],b[1],b[2],b[3],b[4],b[5]);
    std::snprintf(pretty,sizeof(pretty),"%02X:%02X:%02X:%02X:%02X:%02X",b[0],b[1],b[2],b[3],b[4],b[5]);n.mac=pretty;n.compact_mac=compact;
    ESP_LOGI(TAG,"Discovered %s MAC=%s %u entities",n.name.c_str(),n.mac.c_str(),unsigned(n.sensors.size()));}
  for(size_t i=0;i<snap.fields.size();i++)n.receive(i,snap.fields[i].value,now);
  n.receive(snap.fields.size(),rssi,now);n.receive(snap.fields.size()+1,snr,now);
  rssi_=rssi;snr_=snr;ESP_LOGD(TAG,"Accepted snapshot %u RSSI %.1f SNR %.1f",unsigned(h.seq),rssi,snr);
}
void LoraApiGateway::dump_config(){ESP_LOGCONFIG(TAG,"LoRa API Proxy 0.3.0: virtual TCP %u, dynamic sensor registry, mDNS %s",base_port_,mdns_discovery_?"enabled":"disabled");}
void LoraApiGateway::close_node(unsigned node){for(auto &c:clients_)if(c->index==node)c->dead=true;}
void LoraApiGateway::loop(){
  const auto now=millis();
  for(unsigned i=0;i<nodes_.size();i++){
    auto &n=nodes_[i];n.expire(now);if(!n.online)close_node(i);
    if(listeners_[i]<0) continue;
    int fd=::accept(listeners_[i],nullptr,nullptr);
    if(fd<0) continue;
    if(!n.online||clients_.size()>=MAX_CLIENTS||!nonblock(fd)){::close(fd);continue;}
    clients_.push_back(std::make_unique<Client>(fd,i,now));
  }
  update_mdns(now);
  for(auto &c:clients_)c->pump(nodes_[c->index],context_,now);
  for(auto &n:nodes_) {
    for(auto &e:n.sensors) {
      if(!e.dirty) continue;
      e.dirty=false;
      for(auto &c:clients_)if(!c->dead&&c->state.subscribed&&!c->state.closing&& &nodes_[c->index]==&n)c->send_message(sensor_state(e));
    }
  }
  clients_.erase(std::remove_if(clients_.begin(),clients_.end(),[](const auto &c){return c->dead;}),clients_.end());
}
}
