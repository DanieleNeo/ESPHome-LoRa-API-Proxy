#pragma once
#include "wire.h"
#include <mbedtls/gcm.h>
#include <mbedtls/md.h>
namespace esphome::lora_api_wire {
using Key=std::array<uint8_t,32>;
// Domain separation also binds the entire sender MAC, not merely its nonce suffix.
inline bool control_key(const Key &root,const Mac &sender,bool downlink,Key &key){
 const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);if(!md)return false;
 Bytes data{'L','A','P','-','v','2',uint8_t(downlink?1:2)};data.insert(data.end(),sender.begin(),sender.end());
 return mbedtls_md_hmac(md,root.data(),root.size(),data.data(),data.size(),key.data())==0;
}
// The clear header is authenticated as AAD. Never expose unauthenticated payloads to the registry.
inline bool seal(const Key &key,const Header &h,const uint8_t *data,size_t size,Bytes &out){out=header(h);out.resize(HEADER+size+TAG_SIZE);auto n=nonce(h);mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);int r=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key.data(),256);if(r==0)r=mbedtls_gcm_crypt_and_tag(&ctx,MBEDTLS_GCM_ENCRYPT,size,n.data(),n.size(),out.data(),HEADER,data,out.data()+HEADER,TAG_SIZE,out.data()+HEADER+size);mbedtls_gcm_free(&ctx);if(r!=0)out.clear();return r==0;}
inline bool unseal(const Key &key,const Bytes &packet,Header &h,Bytes &out){if(!parse_header(packet,h))return false;size_t size=packet.size()-HEADER-TAG_SIZE;out.resize(size);auto n=nonce(h);mbedtls_gcm_context ctx;mbedtls_gcm_init(&ctx);int r=mbedtls_gcm_setkey(&ctx,MBEDTLS_CIPHER_ID_AES,key.data(),256);if(r==0)r=mbedtls_gcm_auth_decrypt(&ctx,size,n.data(),n.size(),packet.data(),HEADER,packet.data()+HEADER+size,TAG_SIZE,packet.data()+HEADER,out.data());mbedtls_gcm_free(&ctx);if(r!=0)out.clear();return r==0;}
}
