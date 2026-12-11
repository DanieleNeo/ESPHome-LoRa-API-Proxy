#include "../components/lora_api_wire/wire.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include "../components/lora_api_node/nmea_fix.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 auto sentence=[](std::string body){uint8_t crc=0;for(unsigned char c:body)crc^=c;char tail[8];std::snprintf(tail,sizeof(tail),"*%02X\r\n",crc);auto x="$"+body+tail;return Bytes(x.begin(),x.end());};
 using esphome::lora_api_node::rmc_fix;
 assert(rmc_fix(sentence("GNRMC,123456,A,4100.0,N,01200.0,E,0,0,010101"))==1);
 assert(rmc_fix(sentence("GPRMC,123456,V,,,,,,,010101"))==0);
 auto bad=sentence("GNRMC,123456,A,4100.0,N,01200.0,E,0,0,010101");bad[8]^=1;assert(rmc_fix(bad)==-1);
 Snapshot s{"loratracker866","LoRa Tracker",{{"latitude","Latitude","°","",6,41.95f},{"battery_voltage","Battery voltage","V","voltage",2,3.8f},{"missing","Missing","","",0,NAN}}};
 Bytes b;assert(encode(s,b));Snapshot d;assert(decode(b,d));assert(d.fields.size()==3&&d.fields[0].value==41.95f&&std::isnan(d.fields[2].value));
 for(size_t i=0;i<b.size();i++){Bytes cut(b.begin(),b.begin()+i);assert(!decode(cut,d));}Bytes extra=b;extra.push_back(1);assert(!decode(extra,d));auto dup=s;dup.fields.push_back(s.fields[0]);assert(!encode(dup,extra));
 Header h{{1,2,3,4,5,6},1,1,0,2};auto hdr=header(h);hdr.resize(HEADER+CHUNK+TAG_SIZE);Header parsed;assert(parse_header(hdr,parsed));assert(parsed.mac==h.mac&&parsed.count==2);auto n=nonce(h);h.index=1;assert(nonce(h)!=n);h.index=0;
 Assembly a;Bytes out,first(CHUNK,7),last(30,8);assert(!a.accept(h,first,1,out));assert(!a.accept(h,first,2,out));h.index=1;assert(a.accept(h,last,3,out));assert(out.size()==190&&out[160]==8);assert(!a.accept(h,last,4,out));h.seq=2;assert(!a.accept(h,last,5,out));h.index=0;assert(a.accept(h,first,6,out));h.seq=1;assert(!a.accept(h,first,7,out));h.boot=2;assert(!a.accept(h,first,8,out));h.index=1;assert(!a.accept(h,last,31000,out));h.seq=2;assert(!a.accept(h,last,31001,out));h.index=0;assert(a.accept(h,first,31002,out));
 p::Node node;node.name="tracker";node.mac="01:02:03:04:05:06";node.timeout_ms=420000;p::Entity e;e.id="latitude";e.name="Latitude";e.key=p::entity_key(e.id);e.timeout_ms=420000;node.sensors.push_back(e);node.receive(0,41.9f,10);assert(node.online);p::SessionState state;assert(p::dispatch(node,state,{1,{}}).replies[0].type==2);assert(p::dispatch(node,state,{9,{}}).replies[0].type==10);assert(p::dispatch(node,state,{11,{}}).replies.size()==2);assert(p::dispatch(node,state,{20,{}}).replies[0].type==25);assert(p::dispatch(node,state,{7,{}}).replies[0].type==8);p::Message msg{25,{1,2,3}},read;assert(p::decode_inner(p::inner(msg),read)&&read.data==msg.data);node.expire(420010);assert(!node.online&&!node.sensors[0].valid());
 std::cout<<"PASS: GNSS fix guard, codec, malformed/truncated data, duplicate IDs, header/nonce, reassembly, replay in RAM, timeout, API dispatch and framing\n";
}
