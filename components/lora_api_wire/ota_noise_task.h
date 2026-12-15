#pragma once
#include "ota_gateway_lifecycle.h"
#include "ota_network_mailbox.h"
namespace esphome::lora_api_wire::ota {
template<class Server,class Platform> class NoiseUploadTask {
 public:
 using Psk=typename Server::Psk;
 explicit NoiseUploadTask(NetworkMailbox &m):mailbox_(m){}
 ~NoiseUploadTask(){stop();while(running())Platform::yield();wipe();}
 NoiseUploadTask(const NoiseUploadTask&)=delete;NoiseUploadTask& operator=(const NoiseUploadTask&)=delete;
 bool start(const std::string &ip,uint16_t port,const Psk &psk,uint32_t duration,bool healthy,size_t min_heap){
  if(running()||mailbox_.snapshot().state!=NetworkMailbox::State::Idle||!healthy||!port||ip.empty()||ip.size()>=ip_.size()||min_heap<16384||!nonzero(psk)||!Platform::memory_ok(min_heap))return false;
  if(!lease_.grant(Platform::now(),duration,healthy))return false;
  psk_=psk;ip_.fill(0);std::copy(ip.begin(),ip.end(),ip_.begin());port_=port;heap_=min_heap;running_.store(true);
  if(!Platform::spawn(&entry,this)){running_.store(false);stop();wipe();return false;}return true;
 }
 bool refresh(bool healthy){return running()&&lease_.refresh(Platform::now(),healthy);}
 bool authorized()const{return running()&&lease_.permit(Platform::now());}
 void stop(){lease_.revoke();}bool running()const{return running_.load();}bool listening()const{return listening_.load();}
 private:
 void wipe(){volatile uint8_t *p=psk_.data();for(size_t i=0;i<psk_.size();++i)p[i]=0;}
 static void entry(void *p){static_cast<NoiseUploadTask*>(p)->run();Platform::exit();}
 void run(){ {Server server(mailbox_);bool ok=lease_.permit(Platform::now())&&Platform::memory_ok(heap_)&&server.start(ip_.data(),port_,psk_);wipe();
  if(ok&&lease_.permit(Platform::now())){listening_.store(true);while(lease_.permit(Platform::now())&&server.listening()){server.poll(Platform::now(),Platform::memory_ok(heap_));Platform::yield();}}
  listening_.store(false);server.stop();}lease_.revoke();running_.store(false);}
 NetworkMailbox &mailbox_;UploadLease lease_;std::atomic<bool> running_{false},listening_{false};Psk psk_{};std::array<char,16> ip_{};uint16_t port_=0;size_t heap_=0;
};
}
