#pragma once
#include <cstdint>
#include <cstddef>
#define MBEDTLS_MD_SHA256 1
struct mbedtls_md_info_t{};const mbedtls_md_info_t* mbedtls_md_info_from_type(int);int mbedtls_md_hmac(const mbedtls_md_info_t*,const uint8_t*,size_t,const uint8_t*,size_t,uint8_t*);
