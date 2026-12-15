#pragma once
#include "../components/lora_api_wire/ota_manifest.h"
#include <openssl/evp.h>
#include <openssl/x509.h>
#include <openssl/ecdsa.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>
#include <random>
#include <memory>
using namespace esphome::lora_api_wire::ota;
struct OpenSslCrypto {
  bool sha256(const uint8_t *p,size_t n,Digest &out){unsigned len=0;return EVP_Digest(p,n,out.data(),&len,EVP_sha256(),nullptr)==1&&len==out.size();}
  bool verify(const PublicKey &key,const uint8_t *p,size_t n,const Signature &sig){
    // DER SubjectPublicKeyInfo prefix for id-ecPublicKey / prime256v1, SEC1 uncompressed point.
    std::vector<uint8_t> spki{0x30,0x59,0x30,0x13,0x06,0x07,0x2a,0x86,0x48,0xce,0x3d,0x02,0x01,0x06,0x08,0x2a,0x86,0x48,0xce,0x3d,0x03,0x01,0x07,0x03,0x42,0x00};
    spki.insert(spki.end(),key.begin(),key.end());const unsigned char *q=spki.data();
    std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> pub(d2i_PUBKEY(nullptr,&q,spki.size()),EVP_PKEY_free);
    if(!pub||q!=spki.data()+spki.size())return false;
    std::unique_ptr<ECDSA_SIG,decltype(&ECDSA_SIG_free)> es(ECDSA_SIG_new(),ECDSA_SIG_free);
    if(!es)return false;
    BIGNUM *r=BN_bin2bn(sig.data(),32,nullptr),*s=BN_bin2bn(sig.data()+32,32,nullptr);
    if(!r||!s||ECDSA_SIG_set0(es.get(),r,s)!=1){BN_free(r);BN_free(s);return false;}
    std::array<uint8_t,80> der{};unsigned char *d=der.data();const int sz=i2d_ECDSA_SIG(es.get(),&d);
    if(sz<=0||size_t(sz)>der.size())return false;
    std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);
    return ctx&&EVP_DigestVerifyInit(ctx.get(),nullptr,EVP_sha256(),nullptr,pub.get())==1&&EVP_DigestVerify(ctx.get(),der.data(),sz,p,n)==1;
  }
};
inline std::vector<uint8_t> read(const char *p){std::ifstream f(p,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
