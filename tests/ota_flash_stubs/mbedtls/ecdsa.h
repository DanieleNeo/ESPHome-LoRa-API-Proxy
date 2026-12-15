#pragma once
#include <cstddef>
#include <cstdint>
// Declarations for host syntax checking only; not linked or used as crypto.
struct mbedtls_ecp_group{};struct mbedtls_ecp_point{};struct mbedtls_mpi{};
constexpr int MBEDTLS_ECP_DP_SECP256R1=1;
void mbedtls_ecp_group_init(mbedtls_ecp_group*);void mbedtls_ecp_group_free(mbedtls_ecp_group*);
void mbedtls_ecp_point_init(mbedtls_ecp_point*);void mbedtls_ecp_point_free(mbedtls_ecp_point*);
void mbedtls_mpi_init(mbedtls_mpi*);void mbedtls_mpi_free(mbedtls_mpi*);
int mbedtls_ecp_group_load(mbedtls_ecp_group*,int);
int mbedtls_ecp_point_read_binary(const mbedtls_ecp_group*,mbedtls_ecp_point*,const uint8_t*,size_t);
int mbedtls_ecp_check_pubkey(const mbedtls_ecp_group*,const mbedtls_ecp_point*);
int mbedtls_mpi_read_binary(mbedtls_mpi*,const uint8_t*,size_t);
int mbedtls_ecdsa_verify(mbedtls_ecp_group*,const uint8_t*,size_t,const mbedtls_ecp_point*,const mbedtls_mpi*,const mbedtls_mpi*);
