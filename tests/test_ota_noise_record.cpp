#include "../components/lora_api_wire/ota_noise_record.h"
#include <cassert>
#include <iostream>
#include <vector>
using namespace esphome::lora_api_wire::ota;
int main(){
 for(size_t length: {size_t(17),size_t(48),size_t(528)})for(size_t chunk=1;chunk<64;++chunk){
  NoiseRecord tx,rx;assert(tx.prepare(length));for(size_t i=0;i<length;++i)tx.data()[i]=uint8_t(i*3);
  std::vector<uint8_t> wire;unsigned tick=0;
  for(;;){int result=tx.write([&](uint8_t*p,size_t n){if(++tick%3==0)return 0;size_t k=std::min(n,chunk);wire.insert(wire.end(),p,p+k);return int(k);});assert(result>=0);if(result)break;}
  assert(wire.size()==length+3&&wire[0]==1);size_t pos=0;tick=0;
  for(;;){int result=rx.read([&](uint8_t*p,size_t n){if(++tick%3==0)return 0;size_t k=std::min({n,chunk,wire.size()-pos});std::copy_n(wire.data()+pos,k,p);pos+=k;return int(k);},length,length);assert(result>=0);if(result)break;}
  assert(pos==wire.size()&&rx.size()==length&&std::equal(rx.data(),rx.data()+length,tx.data()));tx.reset();rx.reset();assert(tx.size()==0&&rx.size()==0);
 }
 for(auto header: {std::array<uint8_t,3>{0,0,48},std::array<uint8_t,3>{1,0,0},std::array<uint8_t,3>{1,0,47},std::array<uint8_t,3>{1,0,49},std::array<uint8_t,3>{1,255,255}}){NoiseRecord r;assert(r.read([&](uint8_t*p,size_t n){assert(n==3);std::copy(header.begin(),header.end(),p);return 3;},48,48)==-1);}
 NoiseRecord r;assert(r.read([](uint8_t*,size_t){return -1;},48,48)==-1);assert(!r.prepare(529));assert(r.prepare(48));assert(r.write([](uint8_t*,size_t){return -1;})==-1);
 std::cout<<"PASS: 189 fragmented record round trips, partial writes, would-block, exact handshake bounds, invalid headers, EOF and fixed capacity\n";
}
