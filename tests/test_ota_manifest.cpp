#include "ota_test_crypto.h"
int main(int argc,char **argv){
  assert(argc==5);auto bytes=read(argv[1]);auto pub=read(argv[2]);auto other=read(argv[3]);auto image=read(argv[4]);
  assert(bytes.size()==MANIFEST_SIZE&&pub.size()==65&&other.size()==65);
  Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,4096,true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
  OpenSslCrypto crypto;Manifest out;
  auto auth=[&](const auto &b,const Policy &p){return authorize(b.data(),b.size(),p,crypto,out);};
  assert(auth(bytes,policy)==Result::Ok);assert(out.release==42&&out.image_size==image.size());Digest d{};assert(crypto.sha256(image.data(),image.size(),d)&&d==out.image_sha256);
  std::cout<<"PASS: Python signed manifest verified by C++ OpenSSL; exact image digest\n";
  auto p=policy;p.enabled=false;assert(auth(bytes,p)==Result::Disabled);p=policy;p.board="different";assert(auth(bytes,p)==Result::WrongTarget);p=policy;p.target[5]=2;assert(auth(bytes,p)==Result::WrongTarget);
  p=policy;p.installed_release=42;assert(auth(bytes,p)==Result::Rollback);p.installed_release=43;assert(auth(bytes,p)==Result::Rollback);p=policy;p.inactive_capacity=uint32_t(image.size()-1);assert(auth(bytes,p)==Result::Size);
  p=policy;std::copy(other.begin(),other.end(),p.public_key.begin());assert(auth(bytes,p)==Result::WrongKey);
  auto forged=bytes;Digest other_id{};assert(crypto.sha256(other.data(),other.size(),other_id));std::copy_n(other_id.begin(),16,forged.begin()+46);assert(auth(forged,p)==Result::BadSignature);
  std::cout<<"PASS: opt-in, exact target, partition capacity, release floor and pinned key\n";
  for(size_t i=0;i<bytes.size();++i){auto bad=bytes;bad[i]^=1;assert(auth(bad,policy)!=Result::Ok);}
  for(size_t i=0;i<bytes.size();++i)assert(authorize(bytes.data(),i,policy,crypto,out)==Result::Malformed);
  auto bad=bytes;bad.push_back(0);assert(auth(bad,policy)==Result::Malformed);assert(authorize(nullptr,MANIFEST_SIZE,policy,crypto,out)==Result::Malformed);
  std::cout<<"PASS: all 192 byte mutations, 192 truncated lengths, trailing data and null\n";
  std::mt19937 rng(12345);for(unsigned i=0;i<10000;++i){auto b=bytes;for(unsigned j=0;j<3;++j)b[rng()%b.size()]^=uint8_t(1u<<(rng()%8));Manifest tmp;assert(auth(b,policy)!=Result::Ok);(void)tmp;}
  std::cout<<"PASS: 10000 deterministic three-bit mutations\n";
  assert(auth(bytes,policy)==Result::Ok);auto previous=out;bad=bytes;bad[150]^=1;assert(auth(bad,policy)!=Result::Ok&&out.release==previous.release&&out.image_sha256==previous.image_sha256);
  image[0]^=1;assert(crypto.sha256(image.data(),image.size(),d)&&d!=out.image_sha256);
  std::cout<<"PASS: rejected input does not replace authorized metadata; image corruption detectable\n";
}
