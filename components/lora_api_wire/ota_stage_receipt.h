#pragma once
#include "ota_boot.h"
namespace esphome::lora_api_wire::ota {
// Persist only the exact manifest after full staged image verification. This
// receipt is not an authorization; on recovery recheck partition, hash and floor.
using StageReceipt=std::array<uint8_t,200>;
inline StageReceipt encode_stage_receipt(const SignedManifest &m){StageReceipt r{};r[0]='L';r[1]='A';r[2]='V';r[3]='1';std::copy(m.begin(),m.end(),r.begin()+4);put_u32(r.data()+196,checkpoint_crc(r.data(),196));return r;}
inline bool decode_stage_receipt(const StageReceipt &r,SignedManifest &out){
 if(r[0]!='L'||r[1]!='A'||r[2]!='V'||r[3]!='1'||read_le(r.data()+196,4)!=checkpoint_crc(r.data(),196))return false;
 SignedManifest m{};std::copy_n(r.begin()+4,m.size(),m.begin());Manifest parsed{};if(!decode(m.data(),m.size(),parsed))return false;out=m;return true;
}
}
