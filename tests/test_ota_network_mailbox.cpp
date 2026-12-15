#include "../components/lora_api_wire/ota_network_mailbox.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire::ota;
struct Ingress {
 unsigned calls=0,disconnects=0;uint64_t last=0;UploadReply reply=UploadReply::Ok;
 UploadReply request(uint64_t caller,const uint8_t *,size_t n,uint32_t,const Policy &,bool auth){assert(auth&&n);++calls;last=caller;return reply;}
 void disconnect(uint64_t caller){assert(caller);++disconnects;}
};
struct Owner {
 Ingress ingress;NetworkUploadSession<Ingress> session{ingress};
 bool connect(uint64_t c,uint32_t t,bool a){return session.open(c,t,a);}
 void disconnect(){session.close();}
 template<class R,class W>bool poll_network(uint32_t t,const Policy &p,bool a,R r,W w){return session.poll(t,p,a,r,w);}
};
int main(){NetworkMailbox m;NetworkMailboxPump pump(m);Owner o;NetworkMailboxOwner bridge(m,o);Policy p{};p.enabled=true;
 using S=NetworkMailbox::State;std::vector<uint8_t> in{0,0,0,1,3,0,0,0,1,3},out;size_t pos=0;unsigned reads=0;bool stall=true;
 auto read=[&](uint8_t *b,size_t n){++reads;auto k=std::min(n,in.size()-pos);std::copy_n(in.data()+pos,k,b);pos+=k;return int(k);};
 auto write=[&](uint8_t *b,size_t n){assert(n==1);if(stall)return 0;out.push_back(*b);return 1;};
 assert(!pump.offer(0,0)&&pump.offer(1,0)&&!pump.offer(2,0));assert(pump.poll(0,true,read,write)&&reads==0);bridge.poll(0,p,true);assert(pump.poll(0,true,read,write)&&reads==0);
 for(unsigned k=1;k<50;++k){bridge.poll(k,p,true);assert(pump.poll(k,true,read,write));}assert(o.ingress.calls==1&&out.empty());
 stall=false;for(unsigned k=50;k<100;++k){bridge.poll(k,p,true);assert(pump.poll(k,true,read,write));}assert(o.ingress.calls==2&&out==std::vector<uint8_t>({0,0}));
 bridge.poll(100,p,false);assert(!pump.poll(100,true,read,write)&&m.snapshot().state==S::Dead&&!pump.offer(2,100));bridge.poll(101,p,true);assert(m.snapshot().state==S::Idle&&o.ingress.disconnects==1);
 std::cout<<"PASS: demand-driven mailbox, pipelined bytes held until reply actually sent, revocation and no caller reuse before reap\n";
 in={0,0,0,1,5};pos=0;out.clear();o.ingress.reply=UploadReply::Malformed;assert(pump.offer(2,200));for(unsigned k=200;k<230;++k){bridge.poll(k,p,true);if(!pump.poll(k,true,read,write))break;}bridge.poll(230,p,true);assert(out==std::vector<uint8_t>({2})&&m.snapshot().state==S::Idle&&o.ingress.last==2);
 assert(pump.offer(3,UINT32_MAX-5));bridge.poll(UINT32_MAX-4,p,true);assert(pump.poll(2,true,read,write));assert(!pump.poll(29994,true,read,write));bridge.poll(29995,p,true);assert(m.snapshot().state==S::Idle);
 assert(pump.offer(4,100));bridge.poll(100,p,false);assert(!pump.poll(101,true,read,write));bridge.poll(102,p,true);assert(m.snapshot().state==S::Idle);
 assert(pump.offer(5,200));bridge.poll(200,p,true);bridge.poll(201,p,true);assert(!pump.poll(201,true,[](auto *,size_t){return -1;},write));bridge.poll(202,p,true);assert(m.snapshot().state==S::Idle);
 std::cout<<"PASS: malformed reply drained before closure, wrap-safe idle timeout, rejected admission and EOF cleanup\n";
 // A queued reply which has not yet been sent must be discarded on revocation.
 o.ingress.reply=UploadReply::Ok;in={0,0,0,1,3};pos=0;out.clear();stall=true;assert(pump.offer(6,300));for(unsigned k=300;k<330;++k){bridge.poll(k,p,true);assert(pump.poll(k,true,read,write));}uint8_t v=0;assert(m.peek_tx(6,v));bridge.poll(330,p,false);assert(!m.peek_tx(6,v));stall=false;assert(!pump.poll(331,true,read,write));bridge.poll(332,p,true);assert(out.empty()&&m.snapshot().state==S::Idle);
 std::cout<<"PASS: revocation drops unsent reply and pending input, stale caller cannot publish after cleanup\n";
}
