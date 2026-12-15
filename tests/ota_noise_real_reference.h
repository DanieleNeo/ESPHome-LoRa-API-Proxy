#pragma once
// Actual gateway socket responder with the ESPHome Noise-C library, not stubs.
#include "../components/lora_api_wire/ota_noise_esp32.h"
#include <cassert>
#include <chrono>
#include <thread>
#include <atomic>
#include <filesystem>
#include <iostream>
namespace ota_noise_real_test {
using namespace esphome::lora_api_wire::ota;
template<class Ingress> void serve(Ingress &ingress,const Policy &policy,const std::string &dir,uint16_t port){
 #ifdef NDEBUG
 #error Native Noise qualification requires active assertions
 #endif
 assert(noise_init_framework()==0);
 struct Owner {
  NetworkUploadSession<Ingress> session;
  explicit Owner(Ingress &i):session(i){}
  bool connect(uint64_t c,uint32_t t,bool a){return session.open(c,t,a);}
  void disconnect(){session.close();}
  bool poll_network(uint32_t t,const Policy &p,bool a,std::function<int(uint8_t*,size_t)> r,std::function<int(uint8_t*,size_t)> w){return session.poll(t,p,a,r,w);}
 } owner(ingress);
 NetworkMailbox mailbox;NetworkMailboxOwner bridge(mailbox,owner);Esp32NoiseUploadServer server(mailbox);
 Esp32NoiseUploadServer::Psk key{};for(size_t i=0;i<key.size();++i)key[i]=uint8_t(i+1); // public test fixture only
 assert(server.start("127.0.0.1",port,key));
 const auto epoch=std::chrono::steady_clock::now();auto now=[&](){return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-epoch).count());};
 std::atomic<bool> stop{false};
 std::thread worker([&](){while(!stop.load()){server.poll(now(),true);std::this_thread::sleep_for(std::chrono::microseconds(100));}server.stop();});
 std::cout<<"READY "<<port<<std::endl;
 while(now()<60000&&!std::filesystem::exists(dir+"/stop-noise")){
  ingress.tick(now());bridge.poll(now(),policy,true);std::this_thread::sleep_for(std::chrono::microseconds(100));
 }
 stop.store(true);worker.join();bridge.poll(now(),policy,false);assert(mailbox.snapshot().state==NetworkMailbox::State::Idle);
 assert(std::filesystem::exists(dir+"/stop-noise"));
}
}
