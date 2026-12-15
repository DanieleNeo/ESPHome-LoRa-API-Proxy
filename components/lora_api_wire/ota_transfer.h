#pragma once
#include "ota_manifest.h"
#include "ota_compression.h"
#include "ota_delta.h"

namespace esphome::lora_api_wire::ota {
// Host-testable receive engine. A future adapter must bind storage to an inactive
// partition (never the running image), and atomically persist its checkpoint.
constexpr uint32_t BLOCK_SIZE=4096;
constexpr uint32_t CHUNKS_PER_BLOCK=BLOCK_SIZE/CHUNK_SIZE;
static_assert(CHUNKS_PER_BLOCK==32 && BLOCK_SIZE==COMPRESSION_BLOCK_MAX);
using Checkpoint=std::array<uint8_t,44>;
enum class LoadCheckpoint { Missing, Present, Error };
enum class TransferResult { Ok, Unauthorized, Busy, NotActive, CheckpointInvalid,
  DifferentImage, StorageError, InvalidChunk, OutsideWindow, Duplicate,
  Conflict, BlockCommitted, Incomplete, HashMismatch, Verified };
inline void put_u32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=uint8_t(v>>(8*i));}
inline uint32_t checkpoint_crc(const uint8_t *p,size_t n){
  uint32_t c=0xffffffffu;for(size_t i=0;i<n;++i){c^=p[i];for(unsigned j=0;j<8;++j)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;
}
inline Checkpoint encode_checkpoint(const Digest &id,uint32_t offset){
  Checkpoint c{};c[0]='L';c[1]='A';c[2]='C';c[3]='1';std::copy(id.begin(),id.end(),c.begin()+4);
  put_u32(c.data()+36,offset);put_u32(c.data()+40,checkpoint_crc(c.data(),40));return c;
}
inline bool decode_checkpoint(const Checkpoint &c,Digest &id,uint32_t &offset){
  if(c[0]!='L'||c[1]!='A'||c[2]!='C'||c[3]!='1'||read_le(c.data()+40,4)!=checkpoint_crc(c.data(),40))return false;
  std::copy_n(c.begin()+4,32,id.begin());offset=uint32_t(read_le(c.data()+36,4));return nonzero(id);
}
struct TransferProgress {uint32_t image_size=0,committed=0,received_mask=0,required_mask=0;};
// Storage contract (trusted local storage, not peer-controlled):
// load(Checkpoint&) -> LoadCheckpoint; save(const Checkpoint&) -> bool (atomic old/new).
// write_block(offset,p,n) -> bool: durable on success; erase/rewrite that single
// inactive sector safely after interruption; must not modify prior sectors.
// read(offset,p,n) -> bool; hash_image(size,Digest&) -> bool (bounded streaming).
// Any I/O failure closes this engine. Reopen with authenticated manifest and
// reloaded checkpoint; no assumption about whether a failed save committed.
// Caller must serialize access and bind checkpoint to the same inactive slot.
class TransferReceiver {
 public:
  template<class Storage,class Crypto>
  TransferResult begin(const uint8_t *p,size_t n,const Policy &policy,Crypto &crypto,Storage &storage){
    if(active_)return TransferResult::Busy;
    Manifest m{};if(authorize(p,n,policy,crypto,m)!=Result::Ok)return TransferResult::Unauthorized;
    Digest id{};if(!crypto.sha256(p,BODY_SIZE,id)||!nonzero(id))return TransferResult::Unauthorized;
    Checkpoint c{};const auto state=storage.load(c);uint32_t offset=0;
    if(state==LoadCheckpoint::Error)return TransferResult::StorageError;
    if(state==LoadCheckpoint::Present){
      Digest old{};if(!decode_checkpoint(c,old,offset))return TransferResult::CheckpointInvalid;
      if(old!=id)return TransferResult::DifferentImage;
      if(offset>m.image_size||(offset!=m.image_size&&offset%BLOCK_SIZE))return TransferResult::CheckpointInvalid;
    }else if(!storage.save(encode_checkpoint(id,0)))return TransferResult::StorageError;
    id_=id;expected_=m.image_sha256;size_=m.image_size;committed_=offset;mask_=0;active_=true;verified_=false;return TransferResult::Ok;
  }
  TransferProgress progress()const{return {size_,committed_,mask_,required_mask()};}
  bool active()const{return active_;}
  bool verified()const{return active_&&verified_;}
  template<class Storage>
  TransferResult receive(uint32_t index,const uint8_t *p,size_t n,Storage &storage){
    if(!active_)return TransferResult::NotActive;
    const uint64_t offset64=uint64_t(index)*CHUNK_SIZE;
    if(!p||offset64>=size_)return TransferResult::InvalidChunk;
    const auto offset=uint32_t(offset64);
    if(n!=std::min<uint32_t>(CHUNK_SIZE,size_-offset))return TransferResult::InvalidChunk;
    if(offset<committed_){
      std::array<uint8_t,CHUNK_SIZE> old{};if(!storage.read(offset,old.data(),n))return fail();
      return std::equal(old.begin(),old.begin()+n,p)?TransferResult::Duplicate:TransferResult::Conflict;
    }
    if(offset-committed_>=block_length())return TransferResult::OutsideWindow;
    const uint32_t local=offset-committed_, bit=uint32_t(1)<<(local/CHUNK_SIZE);
    if(mask_&bit)return std::equal(buffer_.data()+local,buffer_.data()+local+n,p)?TransferResult::Duplicate:TransferResult::Conflict;
    std::copy_n(p,n,buffer_.data()+local);mask_|=bit;
    if(mask_!=required_mask())return TransferResult::Ok;
    return commit_block(storage);
  }
  // Host/reference sector ingress. Caller must authenticate and assemble the
  // entire encoded record; do not mix packed and ordinary chunks in one window.
  // Decode directly into the existing sector buffer, before any storage I/O.
  template<class Storage> TransferResult receive_packed(uint32_t offset,BlockCodec codec,const uint8_t *p,size_t n,Storage &storage){
    if(!active_)return TransferResult::NotActive;
    if(offset!=committed_||committed_==size_)return TransferResult::OutsideWindow;
    if(mask_)return TransferResult::Busy;
    if(!decode_block(codec,p,n,buffer_.data(),block_length()))return TransferResult::InvalidChunk;
    return commit_block(storage);
  }
  // New reference update ingress: decoder is supplied by caller, with fixed
  // raw LZMA1 settings. Scratch is separate from the receiver output and only
  // needed for compressed instruction records. No activation or radio dispatch.
  template<class Storage,class Base,class Decoder>
  TransferResult receive_update(uint32_t offset,UpdateCodec codec,const uint8_t *p,size_t n,Storage &storage,
       Base &base,const DeltaBase &identity,Decoder &decoder,uint8_t *scratch,size_t scratch_size){
    if(!active_)return TransferResult::NotActive;
    if(offset!=committed_||committed_==size_)return TransferResult::OutsideWindow;
    if(mask_)return TransferResult::Busy;
    const size_t len=block_length();
    if(!p||!n||n>len)return TransferResult::InvalidChunk;
    bool ok=false;
    switch(codec){
      case UpdateCodec::Raw: ok=decode_block(BlockCodec::Raw,p,n,buffer_.data(),len);break;
      case UpdateCodec::Lzma: ok=n<len&&decoder.decode(p,n,buffer_.data(),len);break;
      case UpdateCodec::Delta: ok=decode_delta(p,n,buffer_.data(),len,identity,base);break;
      case UpdateCodec::DeltaLzma: {
        if(n<=2||!scratch||scratch_size<DELTA_MAX||!identity.matches(base))break;
        const size_t decoded=read_le(p,2);
        if(!decoded||decoded>DELTA_MAX||n-2>=decoded)break;
        ok=decoder.decode(p+2,n-2,scratch,decoded)&&decode_delta(scratch,decoded,buffer_.data(),len,identity,base);break;
      }
      default: break;
    }
    if(!ok)return TransferResult::InvalidChunk;
    return commit_block(storage);
  }
  template<class Storage> TransferResult finish(Storage &storage){
    if(!active_)return TransferResult::NotActive;
    if(committed_!=size_)return TransferResult::Incomplete;
    Digest actual{};if(!storage.hash_image(size_,actual))return fail();
    if(actual!=expected_){active_=false;verified_=false;return TransferResult::HashMismatch;}
    verified_=true;return TransferResult::Verified;
  }
 private:
  template<class Storage> TransferResult commit_block(Storage &storage){
    const uint32_t len=block_length(), next=committed_+len;
    if(!storage.write_block(committed_,buffer_.data(),len))return fail();
    if(!storage.save(encode_checkpoint(id_,next)))return fail();
    committed_=next;mask_=0;return TransferResult::BlockCommitted;
  }
  uint32_t block_length()const{return std::min(BLOCK_SIZE,size_-committed_);}
  uint32_t required_mask()const{const auto n=(block_length()+CHUNK_SIZE-1)/CHUNK_SIZE;return n==32?0xffffffffu:(uint32_t(1)<<n)-1;}
  TransferResult fail(){active_=false;verified_=false;mask_=0;return TransferResult::StorageError;}
  std::array<uint8_t,BLOCK_SIZE> buffer_{};
  Digest id_{},expected_{};
  uint32_t size_=0,committed_=0,mask_=0;
  bool active_=false,verified_=false;
};
} // namespace
