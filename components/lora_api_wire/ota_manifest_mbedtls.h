#pragma once
#include "ota_manifest.h"
#include <mbedtls/md.h>
#include <mbedtls/ecdsa.h>
namespace esphome::lora_api_wire::ota {
// Target adapter; requires enabled software P-256 in ESP-IDF mbedTLS.
// This header is not yet included by the running firmware in alpha1.
struct MbedTlsCrypto {
  bool sha256(const uint8_t *p,size_t n,Digest &out){
    const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return md&&mbedtls_md(md,p,n,out.data())==0;
  }
  bool verify(const PublicKey &key,const uint8_t *p,size_t n,const Signature &sig){
    Digest hash{};if(!sha256(p,n,hash))return false;
    mbedtls_ecp_group group;mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point point;mbedtls_ecp_point_init(&point);
    mbedtls_mpi r,s;mbedtls_mpi_init(&r);mbedtls_mpi_init(&s);
    const bool ok=mbedtls_ecp_group_load(&group,MBEDTLS_ECP_DP_SECP256R1)==0&&
      mbedtls_ecp_point_read_binary(&group,&point,key.data(),key.size())==0&&
      mbedtls_ecp_check_pubkey(&group,&point)==0&&
      mbedtls_mpi_read_binary(&r,sig.data(),32)==0&&mbedtls_mpi_read_binary(&s,sig.data()+32,32)==0&&
      mbedtls_ecdsa_verify(&group,hash.data(),hash.size(),&point,&r,&s)==0;
    mbedtls_mpi_free(&s);mbedtls_mpi_free(&r);mbedtls_ecp_point_free(&point);mbedtls_ecp_group_free(&group);
    return ok;
  }
};
}
