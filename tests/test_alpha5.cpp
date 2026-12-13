#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
namespace p=esphome::lora_api_gateway::protocol;
int main(){
 Snapshot s{"node","Node",{}};s.extended=true;
 for(unsigned i=0;i<32;++i){Field f{"s"+std::to_string(i),"Meter "+std::to_string(i),"kWh","",1,float(i)};f.icon="mdi:flash";f.category=2;f.state_class=2;s.fields.push_back(f);}
 Bytes raw;assert(encode_modern(s,raw)&&raw[1]==EXTENDED_DESCRIPTOR&&raw.size()>640);Snapshot d;bool modern=false;
 assert(decode_snapshot(raw,d,modern)&&modern&&d.extended&&d.fields.size()==32&&d.fields[31].value==31&&d.fields[0].state_class==2&&d.fields[0].category==2&&d.fields[0].icon=="mdi:flash");
 for(size_t i=0;i<raw.size();++i)assert(!decode_snapshot(Bytes(raw.begin(),raw.begin()+i),d,modern));
 auto h=schema_fingerprint(s);s.fields[0].value=45;assert(h&&schema_fingerprint(s)==h&&encode_values(s,raw)&&decode_values(raw,d,d)&&d.fields[0].value==45);
 s.fields[0].icon="mdi:counter";assert(schema_fingerprint(s)!=h&&!decode_values(raw,s,d));s.fields[0].category=3;assert(!encode_modern(s,raw));s.fields[0].category=2;s.fields[0].state_class=5;assert(!encode_modern(s,raw));s.fields[0].state_class=3;
 auto invalid=s;invalid.fields.push_back({"extra","Extra","","",0,0});assert(!encode_modern(invalid,raw));invalid=s;for(auto &f:invalid.fields)f.name=std::string(63,'x');assert(!encode_modern(invalid,raw));
 s.extended=false;assert(!encode_modern(s,raw));s.fields.resize(2);assert(encode_modern(s,raw)&&raw[1]!=EXTENDED_DESCRIPTOR&&decode_snapshot(raw,d,modern)&&!d.extended);
 Header hdr{{1,2,3,4,5,6},1,1,0,8,4};Assembly a;Bytes out,part(CHUNK,7);for(unsigned i=0;i<8;i++){hdr.index=i;auto b=header(hdr);b.resize(HEADER+TAG_SIZE+CHUNK);Header read;assert(parse_header(b,read));assert(a.accept(hdr,part,i*5500,out)==(i==7));}assert(out.size()==1280);
 assert(!a.accept(hdr,part,39000,out));hdr.seq=2;hdr.index=0;assert(!a.accept(hdr,part,40000,out));hdr.index=1;assert(!a.accept(hdr,part,51000,out)&&a.mask==2);
 assert(a.radio_hold(62000)&&!a.radio_hold(71000));
 hdr.seq=3;hdr.index=0;assert(!a.accept(hdr,part,72000,out));hdr.index=1;assert(!a.accept(hdr,part,72500,out));hdr.index=0;assert(!a.accept(hdr,part,79000,out)&&a.mask==1);
 hdr.count=9;assert(!a.accept(hdr,part,80000,out));auto packet=header(hdr);packet.resize(HEADER+TAG_SIZE+CHUNK);assert(!parse_header(packet,hdr));
 assert(valid_operation(Operation::SetNumber,31)&&!valid_operation(Operation::SetNumber,32));
 p::Entity e;e.id="energy";e.name="Energy";e.icon="mdi:flash";e.category=2;e.state_class=3;auto m=p::sensor_info(e);assert(m.type==16);auto &b=m.data;assert(std::find(b.begin(),b.end(),uint8_t(42))!=b.end());assert(b[b.size()-4]==80&&b[b.size()-3]==3&&b[b.size()-2]==104&&b.back()==2);
 std::cout<<"PASS: extended descriptor, 32/1280 bounds, metadata round trip, legacy compatibility, fingerprint binding, truncation rejection, 8-part slow reassembly, idle expiry and native API metadata\n";
}
