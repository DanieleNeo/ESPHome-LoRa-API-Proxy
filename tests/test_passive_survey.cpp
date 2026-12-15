#include "../components/lora_api_wire/control.h"
#include "../components/lora_api_gateway/proxy_protocol.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
int main(){Control c;c.epoch=1;c.op=Operation::PassiveSurvey;Control out;assert(decode_control(encode_control(c),out)&&out.op==c.op);c.value=1;assert(!decode_control(encode_control(c),out));
 Receipt r;r.epoch=1;r.sequence=2;r.immediate=r.airtime=true;Receipt got;assert(encode_receipt(r).size()==46);r.passive_capable=true;assert(decode_receipt(encode_receipt(r),got)&&got.passive_capable&&!got.passive_report);r.passive_report=true;for(unsigned i=0;i<40;i+=4){r.passive_bins[i]=200;r.passive_bins[i+1]=180;r.passive_bins[i+2]=210;r.passive_bins[i+3]=50;}auto raw=encode_receipt(r);assert(raw.size()==87&&decode_receipt(raw,got)&&got.passive_bins==r.passive_bins);assert(esphome::lora_api_gateway::protocol::passive_report_text(got).size()<255);
 for(size_t n=48;n<87;++n){Bytes b(raw.begin(),raw.begin()+n);assert(!decode_receipt(b,got));}auto b=raw;b[46]=1;assert(!decode_receipt(b,got));b=raw;b[50]=101;assert(!decode_receipt(b,got));b=raw;b[48]=220;assert(!decode_receipt(b,got));r.status=1;assert(!decode_receipt(encode_receipt(r),got));std::cout<<"PASS: passive survey command, capability, fixed report and malformed receipt rejection\n";
}
