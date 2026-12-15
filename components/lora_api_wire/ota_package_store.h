#pragma once
#include "ota_orchestrator.h"
#include <cstdio>
#include <climits>
namespace esphome::lora_api_wire::ota {
// Portable stdio source for a mounted filesystem (host or future gateway VFS).
// Open file is pinned; publisher must use atomic replacement, never edit in
// place. This class does not mount a filesystem or expose a network service.
class FilePackageSource final:public PackageSource {
 public:
 static std::shared_ptr<const FilePackageSource> open(const char *path,size_t maximum){
  if(!path||!maximum)return {};
  auto p=std::shared_ptr<FilePackageSource>(new FilePackageSource());p->f_=std::fopen(path,"rb");
  if(!p->f_||std::fseek(p->f_,0,SEEK_END)!=0)return {};
  const long n=std::ftell(p->f_);if(n<=0||uint64_t(n)>maximum)return {};
  p->size_=size_t(n);return p;
 }
 ~FilePackageSource()override{if(f_)std::fclose(f_);}
 size_t size()const override{return size_;}
 bool read(size_t off,uint8_t *out,size_t n)const override{
  if(!out||off>size_||n>size_-off||off>size_t(LONG_MAX))return false;
  return std::fseek(f_,long(off),SEEK_SET)==0&&std::fread(out,1,n,f_)==n;
 }
 private:FilePackageSource()=default;FILE *f_=nullptr;size_t size_=0;
};
class PackageSlice final:public PackageSource {
 public:PackageSlice(std::shared_ptr<const PackageSource> p,size_t off,size_t n):p_(std::move(p)),off_(off),n_(n){}
 size_t size()const override{return n_;}
 bool read(size_t off,uint8_t *out,size_t n)const override{return p_&&off_<=p_->size()&&n_<=p_->size()-off_&&off<=n_&&n<=n_-off&&p_->read(off_+off,out,n);}
 private:std::shared_ptr<const PackageSource> p_;size_t off_,n_;
};
// Container: LAPBND01, u32 full size, u32 delta size, signed manifest (192),
// complete package, optional delta package. The manifest authenticates the
// reconstructed target, not the encoding. Receiver still verifies final hash.
class FirmwareBundle {
 public:
 template<class Crypto> static std::shared_ptr<const FirmwareBundle> open(std::shared_ptr<const PackageSource> source,const Policy &policy,Crypto &crypto){
  std::array<uint8_t,16> h{};if(!source||source->size()<16+MANIFEST_SIZE||!source->read(0,h.data(),h.size())||!std::equal(h.begin(),h.begin()+8,"LAPBND01"))return {};
  const size_t f=read_le(h.data()+8,4),d=read_le(h.data()+12,4),off=16+MANIFEST_SIZE;
  if(!f||f>source->size()-off||d!=source->size()-off-f)return {};
  auto b=std::shared_ptr<FirmwareBundle>(new FirmwareBundle());
  if(!source->read(16,b->manifest_.data(),MANIFEST_SIZE)||authorize(b->manifest_.data(),MANIFEST_SIZE,policy,crypto,b->target_)!=Result::Ok)return {};
  if(!b->full_.open(std::make_shared<PackageSlice>(source,off,f),b->target_.image_size)||b->full_.base_size())return {};
  if(d&&(!b->delta_.open(std::make_shared<PackageSlice>(source,off+f,d),b->target_.image_size)||!b->delta_.base_size()))return {};
  return b;
 }
 const Manifest &target()const{return target_;}
 const std::array<uint8_t,MANIFEST_SIZE> &manifest()const{return manifest_;}
 const UpdatePackage &select(uint32_t size,const Digest &digest)const{return *choose_package(full_,delta_,size,digest);}
 private:FirmwareBundle()=default;Manifest target_{};std::array<uint8_t,MANIFEST_SIZE> manifest_{};UpdatePackage full_,delta_;
};
}
