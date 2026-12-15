#include "../components/lora_api_wire/ota_network_session.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace esphome::lora_api_wire::ota;
struct Ingress {
 unsigned calls=0, disconnects=0;uint64_t last_caller=0;std::vector<uint8_t> last;
 UploadReply result=UploadReply::Ok;
 UploadReply request(uint64_t c,const uint8_t *p,size_t n,uint32_t,const Policy &,bool auth){assert(auth);calls++;last_caller=c;last.assign(p,p+n);return result;}
 void disconnect(uint64_t c){assert(c);disconnects++;}
};
int main(){
 Ingress i;NetworkUploadSession<Ingress> s(i);Policy p{};p.enabled=true;
 assert(!s.open(0,0,true)&&!s.open(1,0,false));assert(s.open(1,UINT32_MAX-10,true)&&!s.open(2,0,true));
 std::vector<uint8_t> input{0,0,0,5,1,1,2,3,4,0,0,0,1,3},out;size_t pos=0;unsigned reads=0,writes=0;bool stall=true;
 auto read=[&](uint8_t *b,size_t n){reads++;if(pos==input.size())return 0;assert(n);*b=input[pos++];return 1;};
 auto write=[&](uint8_t *b,size_t n){writes++;assert(n==1);if(stall)return 0;out.push_back(*b);return 1;};
 for(unsigned k=0;k<40;k++)assert(s.poll(k,p,true,read,write));
 assert(i.calls==1&&pos==9&&out.empty()&&i.last_caller==1&&i.last==std::vector<uint8_t>({1,1,2,3,4}));
 stall=false;for(unsigned k=40;k<60;k++)assert(s.poll(k,p,true,read,write));
 assert(i.calls==2&&pos==14&&out==std::vector<uint8_t>({0,0}));assert(!s.poll(60,p,false,read,write)&&i.disconnects==1);
 assert(s.open(2,UINT32_MAX-5,true));assert(s.poll(20,p,true,read,write));assert(!s.poll(29994,p,true,read,write)&&i.disconnects==2);
 // No allocation or dispatch for invalid length.
 for(auto invalid:{std::vector<uint8_t>{0,0,0,0},std::vector<uint8_t>{0,0,16,6},std::vector<uint8_t>{255,255,255,255}}){
  input=invalid;pos=0;assert(s.open(3,0,true));for(unsigned k=0;k<3;k++)assert(s.poll(k,p,true,read,write));assert(!s.poll(3,p,true,read,write));assert(i.calls==2);
 }
 // Absolute deadline even when bytes keep arriving, malformed response once.
 input={0,0,0,1,5};pos=0;out.clear();i.result=UploadReply::Malformed;assert(s.open(4,0,true));for(unsigned k=0;k<6;k++)assert(s.poll(k,p,true,read,write));assert(!s.poll(6,p,true,read,write));assert(out==std::vector<uint8_t>({2})&&i.calls==3);
 input.assign(4105,7);input[0]=0;input[1]=0;input[2]=16;input[3]=5;pos=0;i.result=UploadReply::Ok;assert(s.open(5,0,true));for(unsigned k=0;k<600;k++)assert(s.poll(k*1000,p,true,read,write));assert(!s.poll(600000,p,true,read,write)&&i.calls==3);
 assert(s.open(6,0,true));assert(!s.poll(1,p,true,[](auto *,size_t){return -1;},write));
 assert(s.open(7,0,true));assert(!s.poll(1,p,true,[](auto *,size_t n){return int(n+1);},write));
 assert(s.open(8,0,true));pos=0;for(unsigned k=0;k<4106;k++)assert(s.poll(k,p,true,read,write));assert(i.calls==4&&i.last.size()==4101);assert(!s.poll(4106,p,true,read,[](auto *,size_t){return -1;}));
 std::cout<<"PASS: bounded fragmented application framing, backpressure, no pipelined dispatch, caller isolation, rollover/absolute expiry, oversized frame, malformed reply, EOF, invalid I/O count and max frame\n";
}
