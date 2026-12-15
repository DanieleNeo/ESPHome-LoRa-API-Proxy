#pragma once
// The radio-only node does not load ESPHome Noise. esphome.h includes all headers.
#ifndef LAP_NOISE_REAL_HOST_TEST
#include "esphome/core/defines.h"
#endif
#if defined(USE_LAP_OTA_GATEWAY) || defined(LAP_NOISE_REAL_HOST_TEST)
#include "ota_network_mailbox.h"
#include "ota_noise_record.h"
#ifdef LAP_NOISE_REAL_HOST_TEST
#include <noise/protocol.h>
#else
#include "esphome/components/noise/noise_handshake.h"
#endif
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <memory>
// Noise-C is the implementation already linked by ESPHome. Avoid its higher-level
// responder wrapper in the worker (shared spare ephemeral / loop timing scopes).
namespace esphome::lora_api_wire::ota {
// Candidate ESPHome transport. Dedicated worker; no direct access to flash,
// radio, or supervisor. No plaintext/TLS negotiation or fallback.
class Esp32NoiseUploadServer {
 public:
 using Psk=std::array<uint8_t,32>;
 explicit Esp32NoiseUploadServer(NetworkMailbox &m):mailbox_(m),pump_(m){}
 ~Esp32NoiseUploadServer(){stop();}
 bool start(const char *ip,uint16_t port,const Psk &psk){
  sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);
  if(listener_>=0||!ip||!port||!nonzero(psk)||inet_pton(AF_INET,ip,&a.sin_addr)!=1||!a.sin_addr.s_addr||mailbox_.snapshot().state!=NetworkMailbox::State::Idle)return false;
  listener_=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);int one=1;
  if(listener_<0||!nonblock(listener_)||::setsockopt(listener_,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one))<0||::bind(listener_,reinterpret_cast<sockaddr*>(&a),sizeof(a))<0||::listen(listener_,1)<0){stop();return false;}
  psk_=psk;return true;
 }
 bool listening()const{return listener_>=0;}
 void stop(){drop(0);if(listener_>=0)::close(listener_);listener_=-1;volatile uint8_t *p=psk_.data();for(size_t i=0;i<psk_.size();++i)p[i]=0;}
 void poll(uint32_t now,bool admit){
  if(!listening())return;
  if(client_<0){if(!admit||sequence_==UINT64_MAX||mailbox_.snapshot().state!=NetworkMailbox::State::Idle||(backoff_&&uint32_t(now-closed_)<500))return;
   client_=::accept(listener_,nullptr,nullptr);if(client_<0)return;
   if(!nonblock(client_)){drop(now);return;}started_=now;if(!init_handshake()){drop(now);return;}phase_=1;return;
  }
  if(phase_!=3&&(!admit||uint32_t(now-started_)>=10000)){drop(now);return;}
  if(phase_==1){int r=rx_.read([this](uint8_t *p,size_t n){return receive(p,n);},UPLOAD_NOISE_HANDSHAKE,UPLOAD_NOISE_HANDSHAKE);if(r<0){drop(now);return;}if(!r)return;
   size_t n=0;if(!respond(n)||n!=UPLOAD_NOISE_HANDSHAKE||!tx_.prepare(n)){drop(now);return;}
   rx_.reset();clear_handshake();phase_=2;return;
  }
  if(phase_==2){int r=tx_.write([this](uint8_t *p,size_t n){return transmit(p,n);});if(r<0){drop(now);return;}if(!r)return;tx_.reset();phase_=3;if(!pump_.offer(++sequence_,now))drop(now);return;}
  if(!pump_.poll(now,true,[this](uint8_t *p,size_t n){return read_plain(p,n);},[this](uint8_t *p,size_t n){return write_plain(p,n);}))drop(now);
 }
 private:
 bool init_handshake(){
  NoiseProtocolId id{};id.prefix_id=NOISE_PREFIX_STANDARD;id.pattern_id=NOISE_PATTERN_NN;id.modifier_ids[0]=NOISE_MODIFIER_PSK0;id.dh_id=NOISE_DH_CURVE25519;id.cipher_id=NOISE_CIPHER_CHACHAPOLY;id.hash_id=NOISE_HASH_SHA256;id.hybrid_id=NOISE_DH_NONE;
  return noise_handshakestate_new_by_id(&handshake_,&id,NOISE_ROLE_RESPONDER)==0&&
    noise_handshakestate_set_pre_shared_key(handshake_,psk_.data(),psk_.size())==0&&
    noise_handshakestate_set_prologue(handshake_,reinterpret_cast<const uint8_t*>(UPLOAD_NOISE_PROLOGUE),sizeof(UPLOAD_NOISE_PROLOGUE)-1)==0&&noise_handshakestate_start(handshake_)==0;
 }
 bool respond(size_t &n){NoiseBuffer in,out;noise_buffer_init(in);noise_buffer_init(out);noise_buffer_set_input(in,rx_.data(),rx_.size());noise_buffer_set_output(out,tx_.data(),64);
  if(noise_handshakestate_read_message(handshake_,&in,nullptr)!=0||noise_handshakestate_get_action(handshake_)!=NOISE_ACTION_WRITE_MESSAGE||noise_handshakestate_write_message(handshake_,&out,nullptr)!=0||out.size!=UPLOAD_NOISE_HANDSHAKE||noise_handshakestate_split(handshake_,&send_,&recv_)!=0||!send_||!recv_)return false;
  n=out.size;return true;
 }
 void clear_handshake(){if(handshake_)noise_handshakestate_free(handshake_);handshake_=nullptr;}
 static bool nonblock(int fd){int f=::fcntl(fd,F_GETFL,0);return f>=0&&::fcntl(fd,F_SETFL,f|O_NONBLOCK)==0;}
 static int result(int r){return r>0?r:(r<0&&(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR)?0:-1);}
 int receive(uint8_t *p,size_t n){return result(::recv(client_,p,n,0));}
 int transmit(uint8_t *p,size_t n){
#ifdef MSG_NOSIGNAL
  return result(::send(client_,p,n,MSG_NOSIGNAL));
#else
  return result(::send(client_,p,n,0));
#endif
 }
 int read_plain(uint8_t *p,size_t n){
  if(!plain_){int r=rx_.read([this](uint8_t *q,size_t k){return receive(q,k);},UPLOAD_NOISE_TAG+1,UPLOAD_NOISE_PLAIN+UPLOAD_NOISE_TAG);if(r<=0)return r;
   NoiseBuffer b;noise_buffer_init(b);noise_buffer_set_inout(b,rx_.data(),rx_.size(),rx_.size());if(noise_cipherstate_decrypt(recv_,&b)!=0||!b.size||b.size>UPLOAD_NOISE_PLAIN)return -1;plain_=b.size;offset_=0;}
  size_t k=std::min(n,plain_-offset_);std::copy_n(rx_.data()+offset_,k,p);offset_+=k;if(offset_==plain_){rx_.reset();plain_=offset_=0;}return int(k);
 }
 int write_plain(uint8_t *p,size_t n){if(n!=1)return -1;if(!tx_.size()){tx_.data()[0]=*p;NoiseBuffer b;noise_buffer_init(b);noise_buffer_set_inout(b,tx_.data(),1,1+UPLOAD_NOISE_TAG);if(noise_cipherstate_encrypt(send_,&b)!=0||b.size!=1+UPLOAD_NOISE_TAG||!tx_.prepare(b.size))return -1;}
  int r=tx_.write([this](uint8_t *q,size_t k){return transmit(q,k);});if(r>0)tx_.reset();return r;
 }
 void drop(uint32_t now){pump_.close();if(client_>=0)::close(client_);client_=-1;clear_handshake();if(send_)noise_cipherstate_free(send_);if(recv_)noise_cipherstate_free(recv_);send_=recv_=nullptr;rx_.reset();tx_.reset();plain_=offset_=0;phase_=0;closed_=now;backoff_=true;}
 NetworkMailbox &mailbox_;NetworkMailboxPump pump_;Psk psk_{};NoiseHandshakeState *handshake_=nullptr;NoiseCipherState *send_=nullptr,*recv_=nullptr;NoiseRecord rx_,tx_;int listener_=-1,client_=-1;uint64_t sequence_=0;uint32_t started_=0,closed_=0;size_t plain_=0,offset_=0;uint8_t phase_=0;bool backoff_=false;
};
}

#endif  // gateway OTA or real native interoperability test
