#pragma once
#include "ota_transport.h"
#include <memory>
namespace esphome::lora_api_wire::ota {
// A pinned, immutable random-access source must remain unchanged for the
// lifetime of the index and sender. Implementations need not keep bytes in RAM.
struct PackageSource {
 virtual ~PackageSource()=default;
 virtual size_t size()const=0;
 virtual bool read(size_t off,uint8_t *out,size_t n)const=0;
};
class MemoryPackageSource final:public PackageSource {
 public:explicit MemoryPackageSource(const Bytes &p):p_(p){}
 size_t size()const override{return p_.size();}
 bool read(size_t off,uint8_t *out,size_t n)const override{if(!out||off>p_.size()||n>p_.size()-off)return false;std::copy_n(p_.data()+off,n,out);return true;}
 private:const Bytes &p_;
};
struct UpdateRecord {size_t pos=0;uint16_t size=0;UpdateCodec codec=UpdateCodec::Raw;};
inline bool valid_record(UpdateCodec c,size_t n,size_t output,bool base){
 if(!n||n>output)return false;
 switch(c){case UpdateCodec::Raw:return n==output;case UpdateCodec::Lzma:return n<output;
 case UpdateCodec::Delta:return base&&n>=3;case UpdateCodec::DeltaLzma:return base&&n>2;default:return false;}
}
inline uint32_t packed_mask(size_t n){const auto k=(n+CHUNK_SIZE-1)/CHUNK_SIZE;return k==32?UINT32_MAX:(uint32_t(1)<<k)-1;}
class UpdatePackage {
 public:
 // Memory overload borrows immutable bytes; prefer owning source for runtime.
 bool open(const Bytes &p,uint32_t expected){return open(std::make_shared<MemoryPackageSource>(p),expected);}
 bool open(Bytes &&,uint32_t)=delete;
 bool open(std::shared_ptr<const PackageSource> p,uint32_t expected){
  source_.reset();records_.clear();base_size_=0;base_hash_={};size_=0;
  std::array<uint8_t,48> h{};
  if(!p||p->size()<h.size()||!expected||!p->read(0,h.data(),h.size())||!std::equal(h.begin(),h.begin()+8,"LAPDLT01")||read_le(h.data()+12,4)!=expected)return false;
  uint32_t bs=uint32_t(read_le(h.data()+8,4));Digest hash{};std::copy_n(h.begin()+16,32,hash.begin());if(bool(bs)!=nonzero(hash))return false;
  size_t pos=48;uint32_t off=0;std::vector<UpdateRecord> records;
  while(off<expected){
   std::array<uint8_t,5> r{};if(pos>p->size()||p->size()-pos<r.size()||!p->read(pos,r.data(),r.size()))return false;
   const auto len=std::min(BLOCK_SIZE,expected-off);const auto n=uint16_t(read_le(r.data()+2,2));const auto c=UpdateCodec(r[4]);
   if(read_le(r.data(),2)!=len||!valid_record(c,n,len,bs!=0)||n>p->size()-pos-5)return false;
   records.push_back({pos+5,n,c});pos+=5+n;off+=len;
  }
  if(pos!=p->size())return false;
  source_=std::move(p);records_=std::move(records);size_=expected;base_size_=bs;base_hash_=hash;return true;
 }
 bool ready()const{return bool(source_);}
 uint32_t size()const{return size_;}uint32_t base_size()const{return base_size_;}const Digest &base_hash()const{return base_hash_;}
 const UpdateRecord &record(uint32_t off)const{return records_[off/BLOCK_SIZE];}
 bool part(const UpdateRecord &r,size_t start,Bytes &data)const{
  data.clear();if(!source_||start>=r.size||r.pos>source_->size()||r.size>source_->size()-r.pos)return false;
  const auto n=std::min<size_t>(CHUNK_SIZE,r.size-start);data.resize(3+n);data[0]=uint8_t(r.size);data[1]=uint8_t(r.size>>8);data[2]=uint8_t(r.codec);
  if(!source_->read(r.pos+start,data.data()+3,n)){data.clear();return false;}return true;
 }
 private:std::shared_ptr<const PackageSource> source_;std::vector<UpdateRecord> records_;uint32_t size_=0,base_size_=0;Digest base_hash_{};
};
// Choose delta only for exact observed base identity. Unknown identity or no
// candidate falls back to full image; no inference from version labels.
inline const UpdatePackage *choose_package(const UpdatePackage &full,const UpdatePackage &delta,uint32_t installed_size,const Digest &installed_hash){
 if(delta.ready()&&delta.base_size()&&delta.base_size()==installed_size&&delta.base_hash()==installed_hash&&full.ready()&&full.size()==delta.size()&&!full.base_size())return &delta;
 return full.ready()&&!full.base_size()?&full:nullptr;
}
class PackedReceiveEndpoint {
 public:
 template<class Storage,class Crypto,class Base,class Decoder>
 bool handle(const OtaMessage &m,const Policy &policy,Crypto &crypto,Storage &storage,Base &base,Decoder &decoder,OtaMessage &reply){
  if(!policy.enabled||!nonzero(m.id)||m.op==OtaOp::Status)return false;
  if(nonzero(id_)&&m.id!=id_)return false;
  if(m.op==OtaOp::Plan||m.op==OtaOp::ManifestPart){
   id_=m.id;if(rejected_||receiver_.active())return false;
   if(m.op==OtaOp::Plan){
    if(m.index||m.data.size()!=36)return false;
    if(plan_){if(!std::equal(m.data.begin(),m.data.end(),plan_data_.begin()))rejected_=true;}
    else{std::copy(m.data.begin(),m.data.end(),plan_data_.begin());plan_=true;}
   }else{
    if(m.index>1||m.data.size()!=MANIFEST_SIZE/2)return false;
    const auto bit=uint8_t(1u<<m.index);auto at=manifest_.begin()+m.index*(MANIFEST_SIZE/2);
    if(parts_&bit){if(!std::equal(m.data.begin(),m.data.end(),at))rejected_=true;}else{std::copy(m.data.begin(),m.data.end(),at);parts_|=bit;}
   }
   if(plan_&&parts_==3&&!rejected_){
    Digest d{},base_hash{};Manifest manifest;const uint32_t bs=uint32_t(read_le(plan_data_.data(),4));std::copy_n(plan_data_.begin()+4,32,base_hash.begin());
    // Authorize target before hashing base or touching the checkpoint.
    if(authorize(manifest_.data(),manifest_.size(),policy,crypto,manifest)!=Result::Ok||!crypto.sha256(manifest_.data(),BODY_SIZE,d)||short_id(d)!=id_||bool(bs)!=nonzero(base_hash)||(bs&&!identity_.open(base,bs,base_hash))||receiver_.begin(manifest_.data(),manifest_.size(),policy,crypto,storage)!=TransferResult::Ok)rejected_=true;
   }
   return false;
  }
  if(m.id!=id_)return false;
  if(m.op==OtaOp::RecordPart){
   if(!receiver_.active()||rejected_||receiver_.verified()||m.data.size()<4||m.data.size()>3+CHUNK_SIZE)return false;
   auto p=receiver_.progress();const uint64_t off=uint64_t(m.index)*CHUNK_SIZE;
   if(off<p.committed||off>=uint64_t(p.committed)+BLOCK_SIZE||p.committed==p.image_size)return false;
   const size_t local=size_t(off-p.committed),n=read_le(m.data.data(),2),len=std::min(BLOCK_SIZE,p.image_size-p.committed);const auto codec=UpdateCodec(m.data[2]);
   if(!valid_record(codec,n,len,identity_.size()!=0)||local>=n||m.data.size()!=3+std::min<size_t>(CHUNK_SIZE,n-local))return false;
   if(mask_&&(n!=record_size_||codec!=codec_)){rejected_=true;return false;}
   record_size_=n;codec_=codec;const auto bit=uint32_t(1)<<(local/CHUNK_SIZE);
   if(mask_&bit){if(!std::equal(m.data.begin()+3,m.data.end(),packed_.begin()+local))rejected_=true;return false;}
   std::copy(m.data.begin()+3,m.data.end(),packed_.begin()+local);mask_|=bit;
   if(mask_==packed_mask(n)){
    const auto r=receiver_.receive_update(p.committed,codec_,packed_.data(),n,storage,base,identity_,decoder,scratch_.data(),scratch_.size());
    if(r!=TransferResult::BlockCommitted)rejected_=true;else mask_=0;
   }
   return false;
  }
  if((m.op!=OtaOp::Poll&&m.op!=OtaOp::Finish)||!m.request)return false;
  if(m.op==OtaOp::Finish&&!rejected_&&receiver_.active()&&!receiver_.verified()){
   const auto r=receiver_.finish(storage);if(r!=TransferResult::Verified&&r!=TransferResult::Incomplete)rejected_=true;
  }
  reply={};reply.op=OtaOp::Status;reply.id=id_;reply.request=m.request;
  if(rejected_)reply.status=OtaStatus::Rejected;
  else if(receiver_.active()){reply.status=receiver_.verified()?OtaStatus::Verified:OtaStatus::Active;reply.committed=receiver_.progress().committed;reply.mask=mask_;}
  return true;
 }
  bool verified_manifest(std::array<uint8_t,MANIFEST_SIZE> &out)const{if(rejected_||!receiver_.verified())return false;out=manifest_;return true;}
 private:
 TransferReceiver receiver_;DeltaBase identity_;std::array<uint8_t,MANIFEST_SIZE> manifest_{};std::array<uint8_t,36> plan_data_{};
 std::array<uint8_t,BLOCK_SIZE> packed_{},scratch_{};ImageId id_{};size_t record_size_=0;UpdateCodec codec_=UpdateCodec::Raw;uint32_t mask_=0;uint8_t parts_=0;bool plan_=false,rejected_=false;
};
class PackedSendEndpoint {
 public:
 template<class Crypto> bool begin(const uint8_t *p,size_t n,Crypto &crypto,const UpdatePackage &pkg){
  Manifest m;Digest d{};if(!pkg.ready()||!decode(p,n,m)||m.image_size!=pkg.size()||!crypto.sha256(p,BODY_SIZE,d)||!nonzero(d))return false;
  *this=PackedSendEndpoint{};pkg_=&pkg;std::copy_n(p,n,manifest_.begin());id_=short_id(d);return nonzero(id_);
 }
 bool next(OtaMessage &m){
  if(!pkg_||done_||failed_||pending_)return false;
  if(prepared_){m=message_;return true;}
  m={};m.id=id_;
  if(parts_<2){m.op=OtaOp::ManifestPart;m.index=parts_;auto at=manifest_.begin()+parts_*MANIFEST_SIZE/2;m.data.assign(at,at+MANIFEST_SIZE/2);}
  else if(parts_==2){m.op=OtaOp::Plan;put32(m.data,pkg_->base_size());m.data.insert(m.data.end(),pkg_->base_hash().begin(),pkg_->base_hash().end());}
  else if(!admitted_||committed_==pkg_->size()||burst_>=8||!(required(committed_)&~(mask_|sent_))){
   if(request_==UINT32_MAX){failed_=true;return false;}m.op=admitted_&&committed_==pkg_->size()?OtaOp::Finish:OtaOp::Poll;m.request=request_+1;
  }else{
   const auto missing=required(committed_)&~(mask_|sent_);unsigned i=0;while(!(missing&(uint32_t(1)<<i)))++i;
   m.op=OtaOp::RecordPart;m.index=committed_/CHUNK_SIZE+i;if(!pkg_->part(pkg_->record(committed_),i*CHUNK_SIZE,m.data)){failed_=true;return false;}
  }
  prepared_=true;message_=m;return true;
 }
 bool assign_query(uint32_t q){if(!prepared_||pending_||q<=request_||(message_.op!=OtaOp::Poll&&message_.op!=OtaOp::Finish))return false;message_.request=q;return true;}
 bool transmitted(){if(!prepared_||pending_||failed_||done_)return false;
  if(message_.op==OtaOp::ManifestPart||message_.op==OtaOp::Plan)++parts_;
  else if(message_.op==OtaOp::RecordPart){sent_|=uint32_t(1)<<(message_.index-committed_/CHUNK_SIZE);++burst_;}
  else{request_=message_.request;pending_=true;}prepared_=false;message_.data.clear();return true;
 }
 void timeout(){if(pending_){pending_=false;burst_=8;if(!admitted_)parts_=0;if(++stalls_>=16)failed_=true;}}
 bool accept(const OtaMessage &m){
  if(!pending_||m.op!=OtaOp::Status||m.id!=id_||m.request!=request_)return false;
  if(m.status==OtaStatus::Rejected){pending_=false;failed_=true;return true;}
  if(m.status==OtaStatus::Waiting){if(admitted_||m.committed||m.mask)return false;pending_=false;parts_=0;if(++stalls_>=16)failed_=true;return true;}
  if(m.status!=OtaStatus::Active&&m.status!=OtaStatus::Verified)return false;
  if(m.committed>pkg_->size()||m.committed<committed_||(m.committed!=pkg_->size()&&m.committed%BLOCK_SIZE)||(m.mask&~required(m.committed))||(m.status==OtaStatus::Verified&&m.committed!=pkg_->size()))return false;
  if(admitted_&&(m.committed==committed_&&(m.mask&mask_)!=mask_))return false;
  // In an established session the receiver can commit at most the current block.
  if(admitted_&&m.committed>committed_&&m.committed-committed_>BLOCK_SIZE)return false;
  if(!admitted_||m.committed>committed_||m.mask!=mask_)stalls_=0;else if(++stalls_>=16)failed_=true;
  admitted_=true;committed_=m.committed;mask_=m.mask;sent_=0;burst_=0;pending_=false;done_=m.status==OtaStatus::Verified;return true;
 }
 bool done()const{return done_;}bool failed()const{return failed_;}uint32_t committed()const{return committed_;}
 private:
 uint32_t required(uint32_t off)const{return off>=pkg_->size()?0:packed_mask(pkg_->record(off).size);}
 const UpdatePackage *pkg_=nullptr;std::array<uint8_t,MANIFEST_SIZE> manifest_{};ImageId id_{};OtaMessage message_{};
 uint32_t committed_=0,mask_=0,sent_=0,request_=0;unsigned parts_=0,burst_=0,stalls_=0;bool admitted_=false,prepared_=false,pending_=false,done_=false,failed_=false;
};
}
