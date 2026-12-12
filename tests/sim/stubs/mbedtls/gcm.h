#pragma once
#include <cstdint>
#include <cstddef>
#include <array>
#define MBEDTLS_CIPHER_ID_AES 1
#define MBEDTLS_GCM_ENCRYPT 1
// OpenSSL implements the actual AES-256-GCM operations for this host-only adapter.
struct mbedtls_gcm_context{std::array<uint8_t,32> key{};};
void mbedtls_gcm_init(mbedtls_gcm_context*);void mbedtls_gcm_free(mbedtls_gcm_context*);int mbedtls_gcm_setkey(mbedtls_gcm_context*,int,const uint8_t*,unsigned);int mbedtls_gcm_crypt_and_tag(mbedtls_gcm_context*,int,size_t,const uint8_t*,size_t,const uint8_t*,size_t,const uint8_t*,uint8_t*,size_t,uint8_t*);int mbedtls_gcm_auth_decrypt(mbedtls_gcm_context*,size_t,const uint8_t*,size_t,const uint8_t*,size_t,const uint8_t*,size_t,const uint8_t*,uint8_t*);
