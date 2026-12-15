#pragma once
#include <openssl/evp.h>
#include <cstdint>
#include <cstddef>
#define MBEDTLS_MD_SHA256 1
using mbedtls_md_info_t=EVP_MD;
struct mbedtls_md_context_t{EVP_MD_CTX *ctx;};
inline const mbedtls_md_info_t* mbedtls_md_info_from_type(int){return EVP_sha256();}
inline void mbedtls_md_init(mbedtls_md_context_t *c){c->ctx=nullptr;}
inline int mbedtls_md_setup(mbedtls_md_context_t *c,const mbedtls_md_info_t*,int){c->ctx=EVP_MD_CTX_new();return c->ctx?0:-1;}
inline int mbedtls_md_starts(mbedtls_md_context_t *c){return EVP_DigestInit_ex(c->ctx,EVP_sha256(),nullptr)==1?0:-1;}
inline int mbedtls_md_update(mbedtls_md_context_t *c,const unsigned char *p,size_t n){return EVP_DigestUpdate(c->ctx,p,n)==1?0:-1;}
inline int mbedtls_md_finish(mbedtls_md_context_t *c,unsigned char *p){unsigned len=0;return EVP_DigestFinal_ex(c->ctx,p,&len)==1&&len==32?0:-1;}
inline void mbedtls_md_free(mbedtls_md_context_t *c){EVP_MD_CTX_free(c->ctx);}
#include <openssl/hmac.h>
inline int mbedtls_md_hmac(const mbedtls_md_info_t*,const uint8_t*k,size_t kl,const uint8_t*p,size_t n,uint8_t*out){unsigned len=0;return HMAC(EVP_sha256(),k,int(kl),p,n,out,&len)&&len==32?0:-1;}
inline int mbedtls_md(const mbedtls_md_info_t* md,const uint8_t*p,size_t n,uint8_t*out){unsigned len=0;return EVP_Digest(p,n,out,&len,md,nullptr)==1&&len==32?0:-1;}
