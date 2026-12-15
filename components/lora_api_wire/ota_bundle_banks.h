#pragma once
#include "ota_supervisor.h"
namespace esphome::lora_api_wire::ota {
// Two independent erase-aligned banks, one atomic NVS selector. All access
// serialized by the gateway owner. Never erase a bank with a live source.
// Backend and selector store must outlive every source. No auto provisioning.
using BundleSelector=std::array<uint8_t,16>;
struct BundleSelection {unsigned bank=2;uint32_t size=0;};
inline BundleSelector encode_bundle_selection(BundleSelection s){BundleSelector r{'L','A','B','1',uint8_t(s.bank),0,0,0};put_u32(r.data()+8,s.size);put_u32(r.data()+12,checkpoint_crc(r.data(),12));return r;}
inline bool decode_bundle_selection(const BundleSelector &r,BundleSelection &s){
 if(!std::equal(r.begin(),r.begin()+4,"LAB1")||r[4]>2||r[5]||r[6]||r[7]||read_le(r.data()+12,4)!=checkpoint_crc(r.data(),12))return false;
 auto n=uint32_t(read_le(r.data()+8,4));if(r[4]==2?n!=0:n<16+MANIFEST_SIZE)return false;s={r[4],n};return true;
}
template<class Banks,class Store> class BankBundleUpload {
 class Source final:public PackageSource {
 public:Source(Banks &b,unsigned bank,size_t n):b_(b),bank_(bank),n_(n){}
 size_t size()const override{return n_;}
 bool read(size_t off,uint8_t *p,size_t n)const override{return p&&off<=n_&&n<=n_-off&&(!n||b_.read(bank_,off,p,n));}
 private:Banks &b_;unsigned bank_;size_t n_;
 };
 public:
 static constexpr size_t SECTOR=4096;
 BankBundleUpload(Banks &banks,Store &store):banks_(banks),store_(store){}
 BankBundleUpload(const BankBundleUpload&)=delete;BankBundleUpload& operator=(const BankBundleUpload&)=delete;
 bool recover(){if(active_)return false;prepared_=0;ready_=false;BundleSelector r{};BundleSelection s{};
  if(!geometry()||store_.load(r)!=JobLoad::Present||!decode_bundle_selection(r,s)||(s.bank<2&&s.size>banks_.capacity(s.bank)))return false;
  // Don't reinterpret an existing pinned source with a different length.
  if(s.bank<2){auto p=pins_[s.bank].lock();if(p&&p->size()!=s.size)return false;}
  selected_=s;ready_=true;return true;
 }
 bool provision_empty(bool authorized){if(!authorized||active_||ready_||!geometry()||!pins_[0].expired()||!pins_[1].expired())return false;BundleSelector r{};if(store_.load(r)!=JobLoad::Missing)return false;if(!store_.save(encode_bundle_selection({}))||!recover()||selected_.bank!=2){ready_=false;return false;}return true;}
 bool ready()const{return ready_;}
 size_t limit()const{return std::min(banks_.capacity(0),banks_.capacity(1));}
 std::shared_ptr<const PackageSource> source(){if(!ready_||selected_.bank>=2)return {};return pin(selected_.bank,selected_.size);}
 template<class Crypto> auto open(const Policy &p,Crypto &c){return FirmwareBundle::open(source(),p,c);}
 // One explicit maintenance step, never called automatically by network ingress.
 // Only the next writable bank is touched; preparation is volatile and discarded
 // on abort/recovery. Caller schedules each erase in an appropriate RF window.
 bool preerase_next_sector(bool authorized){
  if(!authorized||!ready_||active_||prepared_>=limit())return false;
  const unsigned bank=selected_.bank==0?1:0;
  if(!pins_[bank].expired())return false;
  if(!banks_.erase(bank,prepared_,SECTOR)){prepared_=0;return false;}
  prepared_+=SECTOR;return true;
 }
 size_t prepared_bytes()const{return prepared_;}
 size_t published_bytes()const{return ready_&&selected_.bank<2?selected_.size:0;}
 bool begin(size_t size,bool authorized){if(!ready_||active_||!authorized||size<16+MANIFEST_SIZE||size>limit()||size>UINT32_MAX)return false;
  unsigned bank=selected_.bank==0?1:0;if(!pins_[bank].expired())return false;
  bank_=bank;expected_=size;written_=flushed_=used_=0;active_=true;return true;
 }
 bool append(size_t offset,const uint8_t *p,size_t n){if(!active_)return false;
  if(!p||!n||n>SECTOR||offset!=written_||n>expected_-written_){abort();return false;}
  while(n){size_t k=std::min(n,SECTOR-used_);std::copy_n(p,k,buffer_.data()+used_);p+=k;n-=k;used_+=k;written_+=k;
   if(used_==SECTOR&&!flush()){abort();return false;}}
  return true;
 }
 template<class Crypto> bool finish(const Policy &p,Crypto &c){if(!active_)return false;
  if(written_!=expected_||(used_&&!flush())){abort();return false;}
  auto candidate=pin(bank_,expected_);auto bundle=FirmwareBundle::open(candidate,p,c);const bool valid=bool(bundle);bundle.reset();candidate.reset();
  if(!valid){abort();return false;}
  BundleSelection next{bank_,uint32_t(expected_)};abort();
  // Failed commit may actually have persisted: block until explicit reread.
  ready_=false;if(!store_.save(encode_bundle_selection(next)))return false;
  if(!recover()||selected_.bank!=next.bank||selected_.size!=next.size){ready_=false;return false;}return true;
 }
 void abort(){active_=false;expected_=written_=flushed_=used_=prepared_=0;}
 private:
 bool geometry()const{return banks_.capacity(0)>=SECTOR&&banks_.capacity(1)>=SECTOR&&banks_.capacity(0)%SECTOR==0&&banks_.capacity(1)%SECTOR==0&&limit()<=UINT32_MAX;}
 std::shared_ptr<const PackageSource> pin(unsigned bank,size_t n){auto p=pins_[bank].lock();if(p)return p->size()==n?p:nullptr;auto q=std::make_shared<Source>(banks_,bank,n);pins_[bank]=q;return q;}
 bool flush(){if(!used_||flushed_>=banks_.capacity(bank_)||banks_.capacity(bank_)-flushed_<SECTOR)return false;
  std::fill(buffer_.begin()+used_,buffer_.end(),0xff);
  if((flushed_>=prepared_&&!banks_.erase(bank_,flushed_,SECTOR))||!banks_.write(bank_,flushed_,buffer_.data(),SECTOR))return false;
  std::array<uint8_t,256> check{};for(size_t i=0;i<SECTOR;i+=check.size())if(!banks_.read(bank_,flushed_+i,check.data(),check.size())||!std::equal(check.begin(),check.end(),buffer_.begin()+i))return false;
  flushed_+=SECTOR;used_=0;return true;
 }
 Banks &banks_;Store &store_;std::array<std::weak_ptr<const PackageSource>,2> pins_{};BundleSelection selected_{};
 alignas(16) std::array<uint8_t,SECTOR> buffer_{};size_t expected_=0,written_=0,flushed_=0,used_=0,prepared_=0;unsigned bank_=0;bool active_=false,ready_=false;
};
}
