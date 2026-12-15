#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <string_view>

namespace esphome::lora_api_wire::ota {
// Signed application image identity. No flash or radio side effects.
constexpr size_t BODY_SIZE=128, SIGNATURE_SIZE=64, MANIFEST_SIZE=192;
constexpr uint16_t CHUNK_SIZE=128;
using Body=std::array<uint8_t,BODY_SIZE>;
using Signature=std::array<uint8_t,SIGNATURE_SIZE>;
using Digest=std::array<uint8_t,32>;
using PublicKey=std::array<uint8_t,65>; // uncompressed SEC1 P-256 point
using KeyId=std::array<uint8_t,16>;
using Target=std::array<uint8_t,6>;
using BuildId=std::array<uint8_t,16>;
struct Manifest {
  std::array<char,32> board{};
  Target target{}; KeyId key_id{};
  uint64_t release=0; uint32_t image_size=0;
  Digest image_sha256{}; BuildId build_id{};
};
struct Policy {
  std::string_view board;
  Target target{};
  PublicKey public_key{};
  uint64_t installed_release=0; // trusted, durable floor required by future caller
  uint32_t inactive_capacity=0; // trusted actual partition capacity
  bool enabled=false;
};
enum class Result { Ok, Disabled, Malformed, WrongTarget, Size, Rollback, WrongKey, CryptoFailure, BadSignature };
template<class A> inline bool nonzero(const A &a){return std::any_of(a.begin(),a.end(),[](auto v){return v!=0;});}
inline uint64_t read_le(const uint8_t *p,size_t n){uint64_t v=0;for(size_t i=0;i<n;++i)v|=uint64_t(p[i])<<(8*i);return v;}
inline bool board_char(uint8_t c){return (c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'||c=='_';}
inline bool decode(const uint8_t *p,size_t n,Manifest &out){
  constexpr std::array<uint8_t,8> magic{'L','A','P','O','T','A','0','1'};
  if(!p||n!=MANIFEST_SIZE||!std::equal(magic.begin(),magic.end(),p))return false;
  Manifest m; bool pad=false;
  for(size_t i=0;i<32;++i){const auto c=p[8+i];if(!c)pad=true;else if(pad||!board_char(c))return false;m.board[i]=char(c);}
  if(!m.board[0]||!pad)return false;
  std::copy_n(p+40,6,m.target.begin());std::copy_n(p+46,16,m.key_id.begin());
  m.release=read_le(p+62,8);m.image_size=uint32_t(read_le(p+70,4));
  std::copy_n(p+74,32,m.image_sha256.begin());std::copy_n(p+106,16,m.build_id.begin());
  if(read_le(p+122,2)!=CHUNK_SIZE||read_le(p+124,4)!=0||!nonzero(m.target)||
     (m.target[0]&1)||!nonzero(m.key_id)||!m.release||!m.image_size||!nonzero(m.image_sha256)||!nonzero(m.build_id))return false;
  out=m;return true;
}
// Crypto backend must supply SHA-256 and actual P-256 verification; no network
// key or manifest-controlled public key is accepted. Output only on success.
template<class Crypto> Result authorize(const uint8_t *p,size_t n,const Policy &policy,Crypto &crypto,Manifest &out){
  if(!policy.enabled)return Result::Disabled;
  Manifest m;if(!decode(p,n,m))return Result::Malformed;
  if(std::string_view(m.board.data())!=policy.board||m.target!=policy.target)return Result::WrongTarget;
  if(m.image_size>policy.inactive_capacity)return Result::Size;
  if(m.release<=policy.installed_release)return Result::Rollback;
  if(policy.public_key[0]!=4)return Result::WrongKey;
  Digest key_hash{};if(!crypto.sha256(policy.public_key.data(),policy.public_key.size(),key_hash))return Result::CryptoFailure;
  if(!std::equal(m.key_id.begin(),m.key_id.end(),key_hash.begin()))return Result::WrongKey;
  Signature sig{};std::copy_n(p+BODY_SIZE,SIGNATURE_SIZE,sig.begin());
  if(!crypto.verify(policy.public_key,p,BODY_SIZE,sig))return Result::BadSignature;
  out=m;return Result::Ok;
}
} // namespace
