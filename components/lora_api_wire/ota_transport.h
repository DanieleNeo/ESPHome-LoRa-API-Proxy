#pragma once
#include "ota_transfer.h"
#include "wire.h"
namespace esphome::lora_api_wire::ota {
// Dedicated application protocol, carried only inside an authenticated OTA
// session. An ID is the first 128 bits of SHA256 of the signed canonical body.
// This is a routing discriminator, NOT the authorization check or checkpoint ID.
using ImageId=std::array<uint8_t,16>;
inline ImageId short_id(const Digest &d){ImageId id{};std::copy_n(d.begin(),id.size(),id.begin());return id;}
enum class OtaOp:uint8_t { ManifestPart=1, Chunk=2, Poll=3, Finish=4, Status=5, Plan=6, RecordPart=7, BootChallenge=8, BootResponse=9, InstalledQuery=10, InstalledReport=11, Activate=12 };
inline bool ota_uplink(OtaOp op){return op==OtaOp::Status||op==OtaOp::BootChallenge||op==OtaOp::InstalledReport;}
enum class OtaStatus:uint8_t { Waiting=0, Active=1, Verified=2, Rejected=3 };
struct OtaMessage {
 OtaOp op=OtaOp::Poll; ImageId id{}; uint32_t index=0,request=0,committed=0,mask=0;
 OtaStatus status=OtaStatus::Waiting; Bytes data;
};
inline bool encode_message(const OtaMessage &m,Bytes &out){
 if(!nonzero(m.id))return false;
 Bytes b{uint8_t(m.op)};b.insert(b.end(),m.id.begin(),m.id.end());
 switch(m.op){
 case OtaOp::ManifestPart: if(m.index>1||m.data.size()!=MANIFEST_SIZE/2)return false;put32(b,m.index);b.insert(b.end(),m.data.begin(),m.data.end());break;
 case OtaOp::BootChallenge:case OtaOp::BootResponse:case OtaOp::InstalledQuery:case OtaOp::InstalledReport:case OtaOp::Activate: if(m.index||!m.request||m.data.size()!=52)return false;put32(b,m.request);b.insert(b.end(),m.data.begin(),m.data.end());break;
 case OtaOp::Plan: if(m.index||m.data.size()!=36)return false;put32(b,m.index);b.insert(b.end(),m.data.begin(),m.data.end());break;
 case OtaOp::RecordPart: if(m.data.size()<4||m.data.size()>3+CHUNK_SIZE)return false;put32(b,m.index);b.insert(b.end(),m.data.begin(),m.data.end());break;
 case OtaOp::Chunk: if(m.data.empty()||m.data.size()>CHUNK_SIZE)return false;put32(b,m.index);b.insert(b.end(),m.data.begin(),m.data.end());break;
 case OtaOp::Poll:case OtaOp::Finish:if(!m.request||!m.data.empty())return false;put32(b,m.request);break;
 case OtaOp::Status:if(!m.request||uint8_t(m.status)>3||!m.data.empty())return false;put32(b,m.request);b.push_back(uint8_t(m.status));put32(b,m.committed);put32(b,m.mask);break;
 default:return false;
 }
 if(b.size()>CHUNK)return false;
 out=std::move(b);return true;
}
inline bool decode_message(const Bytes &b,OtaMessage &out){
 if(b.size()<21||b.size()>CHUNK)return false;
 OtaMessage m;m.op=OtaOp(b[0]);std::copy_n(b.begin()+1,16,m.id.begin());const auto v=get32(b.data()+17);
 if(!nonzero(m.id))return false;
 switch(m.op){
 case OtaOp::ManifestPart:if(v>1||b.size()!=21+MANIFEST_SIZE/2)return false;m.index=v;m.data.assign(b.begin()+21,b.end());break;
 case OtaOp::BootChallenge:case OtaOp::BootResponse:case OtaOp::InstalledQuery:case OtaOp::InstalledReport:case OtaOp::Activate:if(!v||b.size()!=73)return false;m.request=v;m.data.assign(b.begin()+21,b.end());break;
 case OtaOp::Plan:if(v||b.size()!=57)return false;m.data.assign(b.begin()+21,b.end());break;
 case OtaOp::RecordPart:if(b.size()<25||b.size()>24+CHUNK_SIZE)return false;m.index=v;m.data.assign(b.begin()+21,b.end());break;
 case OtaOp::Chunk:if(b.size()<=21||b.size()>21+CHUNK_SIZE)return false;m.index=v;m.data.assign(b.begin()+21,b.end());break;
 case OtaOp::Poll:case OtaOp::Finish:if(!v||b.size()!=21)return false;m.request=v;break;
 case OtaOp::Status:if(!v||b.size()!=30||b[21]>3)return false;m.request=v;m.status=OtaStatus(b[21]);m.committed=get32(b.data()+22);m.mask=get32(b.data()+26);break;
 default:return false;
 }
 out=std::move(m);return true;
}
inline uint32_t window_mask(uint32_t size,uint32_t offset){
 if(offset>=size)return 0;
 const uint32_t n=(std::min(BLOCK_SIZE,size-offset)+CHUNK_SIZE-1)/CHUNK_SIZE;
 return n==32?UINT32_MAX:(uint32_t(1)<<n)-1;
}
// Caller supplies messages ONLY after peer/session authentication and replay
// checking. Storage belongs exclusively to this receiver for its lifetime.
class OtaReceiveEndpoint {
 public:
 template<class Storage,class Crypto>
 bool handle(const OtaMessage &m,const Policy &policy,Crypto &crypto,Storage &storage,OtaMessage &reply){
  if(!policy.enabled||m.op==OtaOp::Status)return false;
  if(m.op==OtaOp::ManifestPart){
   if(m.index>1||m.data.size()!=MANIFEST_SIZE/2)return false;
   if(receiver_.active()||rejected_)return false;
   if(parts_&&m.id!=id_)return false;
   id_=m.id;const auto bit=uint8_t(1u<<m.index);auto p=manifest_.begin()+m.index*(MANIFEST_SIZE/2);
   if(parts_&bit){if(!std::equal(m.data.begin(),m.data.end(),p))rejected_=true;return false;}
   std::copy(m.data.begin(),m.data.end(),p);parts_|=bit;
   if(parts_==3){Digest d{};if(!crypto.sha256(manifest_.data(),BODY_SIZE,d)||short_id(d)!=id_||receiver_.begin(manifest_.data(),manifest_.size(),policy,crypto,storage)!=TransferResult::Ok)rejected_=true;}
   return false;
  }
  if(m.id!=id_)return false;
  if(m.op==OtaOp::Chunk){
   if(!receiver_.active()||rejected_)return false;
   const auto r=receiver_.receive(m.index,m.data.data(),m.data.size(),storage);
   if(r==TransferResult::Conflict||r==TransferResult::StorageError)rejected_=true;
   return false;
  }
  if(m.op!=OtaOp::Poll&&m.op!=OtaOp::Finish)return false;
  if(!m.request)return false;
  if(m.op==OtaOp::Finish&&receiver_.active()&&!rejected_&&!receiver_.verified()){
   const auto r=receiver_.finish(storage);if(r!=TransferResult::Verified&&r!=TransferResult::Incomplete)rejected_=true;
  }
  reply={};reply.op=OtaOp::Status;reply.id=id_;reply.request=m.request;
  if(rejected_)reply.status=OtaStatus::Rejected;
  else if(receiver_.active()){
   reply.status=receiver_.verified()?OtaStatus::Verified:OtaStatus::Active;
   const auto p=receiver_.progress();reply.committed=p.committed;reply.mask=p.received_mask;
  }
  return true;
 }
 private:
 TransferReceiver receiver_;std::array<uint8_t,MANIFEST_SIZE> manifest_{};ImageId id_{};uint8_t parts_=0;bool rejected_=false;
};
// One outstanding status query, at most eight chunks between queries. Image
// source is streamed by the caller. A new authenticated session creates a new
// sender and receiver; persisted progress is learned from the first status.
class OtaSendEndpoint {
 public:
 template<class Crypto> bool begin(const uint8_t *p,size_t n,Crypto &crypto){
  Manifest m;Digest d{};if(!decode(p,n,m)||!crypto.sha256(p,BODY_SIZE,d))return false;
  *this=OtaSendEndpoint{};std::copy_n(p,n,manifest_.begin());id_=short_id(d);size_=m.image_size;return nonzero(id_);
 }
 // A prepared message is stable while blocked by airtime, ordinary traffic or
 // the driver. Advance only after actual TX admission (not on prepare).
 template<class Read> bool next(Read read,OtaMessage &m){
  if(!size_||done_||failed_||pending_)return false;
  if(prepared_){m=prepared_message_;return true;}
  m={};m.id=id_;
  if(parts_<2){m.op=OtaOp::ManifestPart;m.index=parts_;auto p=manifest_.begin()+parts_*(MANIFEST_SIZE/2);m.data.assign(p,p+MANIFEST_SIZE/2);}
  else if(!admitted_||burst_>=8||!(window_mask(size_,committed_)&~(mask_|sent_))){
   if(request_==UINT32_MAX){failed_=true;return false;}
   m.op=admitted_&&committed_==size_?OtaOp::Finish:OtaOp::Poll;m.request=request_+1;
  }else{
   uint32_t missing=window_mask(size_,committed_)&~(mask_|sent_);unsigned i=0;while(!(missing&(uint32_t(1)<<i)))++i;
   const uint32_t off=committed_+i*CHUNK_SIZE;m.op=OtaOp::Chunk;m.index=off/CHUNK_SIZE;m.data.resize(std::min<uint32_t>(CHUNK_SIZE,size_-off));
   if(!read(off,m.data.data(),m.data.size())){failed_=true;return false;}
  }
  prepared_message_=m;prepared_=true;return true;
 }
 bool transmitted(){
  if(!prepared_||pending_||failed_||done_)return false;
  const auto &m=prepared_message_;
  if(m.op==OtaOp::ManifestPart)++parts_;
  else if(m.op==OtaOp::Chunk){sent_|=uint32_t(1)<<((m.index*CHUNK_SIZE-committed_)/CHUNK_SIZE);++burst_;}
  else{request_=m.request;pending_=true;}
  prepared_=false;prepared_message_.data.clear();return true;
 }
 // A timeout never advances durable progress; send a fresh correlated query.
 void timeout(){if(pending_){pending_=false;burst_=8;if(!admitted_)parts_=0;if(++stalls_>=16)failed_=true;}}
 bool accept(const OtaMessage &m){
  if(!pending_||m.op!=OtaOp::Status||m.id!=id_||m.request!=request_)return false;
  if(m.status==OtaStatus::Rejected){failed_=true;pending_=false;return true;}
  if(m.status==OtaStatus::Waiting){if(m.committed||m.mask||admitted_)return false;pending_=false;parts_=0;if(++stalls_>=16)failed_=true;return true;}
  if(m.status!=OtaStatus::Active&&m.status!=OtaStatus::Verified)return false;
  if(m.committed>size_||m.committed<committed_||(m.committed!=size_&&m.committed%BLOCK_SIZE)||
     (m.mask&~window_mask(size_,m.committed))||(m.status==OtaStatus::Verified&&m.committed!=size_))return false;
  if(admitted_&&m.committed==committed_&&(m.mask&mask_)!=mask_)return false; // reset requires fresh session
  if(!admitted_||m.committed>committed_||m.mask!=mask_)stalls_=0;else if(++stalls_>=16)failed_=true;
  admitted_=true;committed_=m.committed;mask_=m.mask;sent_=0;burst_=0;pending_=false;done_=m.status==OtaStatus::Verified;return true;
 }
 bool done()const{return done_;}bool failed()const{return failed_;}uint32_t committed()const{return committed_;}
 private:
 std::array<uint8_t,MANIFEST_SIZE> manifest_{};ImageId id_{};uint32_t size_=0,committed_=0,mask_=0,sent_=0,request_=0;
 OtaMessage prepared_message_{};bool prepared_=false;
 unsigned parts_=0,burst_=0,stalls_=0;bool admitted_=false,pending_=false,done_=false,failed_=false;
};
} // namespace
