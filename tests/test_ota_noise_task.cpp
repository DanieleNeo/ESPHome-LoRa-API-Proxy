#include "../components/lora_api_wire/ota_noise_task.h"
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
using namespace esphome::lora_api_wire::ota;
struct Platform {
 static inline std::atomic<uint32_t> t{0};static inline std::atomic<bool> memory{true},spawn_ok{true};
 static uint32_t now(){return t.load();}static bool memory_ok(size_t){return memory.load();}
 static bool spawn(void(*fn)(void*),void*p){if(!spawn_ok)return false;std::thread(fn,p).detach();return true;}
 static void yield(){std::this_thread::sleep_for(std::chrono::milliseconds(1));}static void exit(){}
};
struct Server {
 using Psk=std::array<uint8_t,32>;
 static inline std::atomic<unsigned> starts{0},stops{0},polls{0},admissions{0};static inline std::atomic<bool> good{true};
 explicit Server(NetworkMailbox&){}
 bool start(const char* ip,uint16_t port,const Psk &c){assert(std::string(ip)=="192.168.1.10"&&port==8443&&c[0]==7&&c[31]==99);++starts;return live=good;}
 bool listening()const{return live;}
 void poll(uint32_t,bool admit){++polls;if(admit)++admissions;}
 void stop(){live=false;++stops;}bool live=false;
};
template<class F> void await(F pred){for(unsigned i=0;i<2000&&!pred();++i)Platform::yield();assert(pred());}
int main(){
 UploadLease l;assert(!l.grant(0,0,true)&&!l.grant(0,600001,true)&&!l.grant(0,1,false));assert(l.grant(UINT32_MAX-10,100,true));assert(l.permit(20));assert(l.refresh(30,true));assert(!l.permit(100));assert(!l.refresh(100,true));assert(l.grant(0,10000,true));assert(l.refresh(4999,true));assert(l.permit(4998));assert(!l.permit(9999));assert(!l.refresh(10000,true));assert(l.grant(10001,1000,true));assert(!l.refresh(10002,false));assert(!l.refresh(10003,true));assert(!l.permit(10003));
 UploadLatencyGuard g;assert(!g.configure(0)&&g.configure(1000));assert(g.observe(1000));assert(!g.observe(1001));assert(!g.observe(1)&&g.peak_us()==1001);g.reset();assert(g.observe(0)&&!g.tripped()&&g.peak_us()==0);std::cout<<"PASS: bounded lease, rollover, heartbeat, health revocation and sticky latency trip\n";
 NetworkMailbox m;NoiseUploadTask<Server,Platform> task(m);Server::Psk creds{};creds[0]=7;creds[31]=99;
 auto start=[&](uint32_t duration=10000){return task.start("192.168.1.10",8443,creds,duration,true,65536);};
 assert(!task.start("192.168.1.10",8443,{},10000,true,65536));
 Platform::memory=false;assert(!start());Platform::memory=true;Platform::spawn_ok=false;assert(!start()&&!task.running());Platform::spawn_ok=true;assert(!start(0));assert(m.offer(1));assert(!start());m.worker_close(1);assert(m.reap(1));
 assert(start());assert(!start());await([&]{return task.listening()&&Server::polls>0;});assert(task.authorized());Platform::t=100;assert(task.refresh(true));Platform::memory=false;auto p=Server::polls.load();await([&]{return Server::polls>p+3;});auto a=Server::admissions.load();p=Server::polls.load();await([&]{return Server::polls>p+3;});assert(Server::admissions==a);task.stop();await([&]{return !task.running();});assert(!task.authorized()&&!task.listening());
 Platform::memory=true;assert(start());await([&]{return task.listening();});Platform::t=5100;await([&]{return !task.running();});assert(!task.authorized());
 Platform::t=UINT32_MAX-10;assert(start(100));await([&]{return task.listening();});Platform::t=20;assert(task.refresh(true));Platform::t=100;await([&]{return !task.running();});
 Server::good=false;assert(start());await([&]{return !task.running();});assert(!task.listening()&&!task.authorized());Server::good=true;
 assert(start());await([&]{return task.listening();});assert(!task.refresh(false));await([&]{return !task.running();});assert(!task.authorized());
 assert(Server::starts==5&&Server::stops==5);std::cout<<"PASS: Noise PSK threaded worker, explicit grant, memory admission, spawn/start failures, mailbox exclusion, revocation, rollover expiry and clean restart\n";
}
