#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_transfer.h"
#include <numeric>
struct Store {
  std::vector<uint8_t> data;
  Checkpoint cp{};bool present=false;
  bool load_error=false,write_error=false,save_error=false,save_then_error=false,read_error=false,hash_error=false;
  unsigned writes=0,saves=0;
  explicit Store(size_t n):data(n,0xff){}
  LoadCheckpoint load(Checkpoint &out){if(load_error)return LoadCheckpoint::Error;if(!present)return LoadCheckpoint::Missing;out=cp;return LoadCheckpoint::Present;}
  bool save(const Checkpoint &c){++saves;if(save_error)return false;cp=c;present=true;return !save_then_error;}
  bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&n<=BLOCK_SIZE&&off+n<=data.size());++writes;if(write_error){std::copy_n(p,n/2,data.begin()+off);return false;}std::copy_n(p,n,data.begin()+off);return true;}
  bool read(uint32_t off,uint8_t *p,size_t n){if(read_error)return false;assert(off+n<=data.size());std::copy_n(data.data()+off,n,p);return true;}
  bool hash_image(uint32_t n,Digest &d){if(hash_error)return false;assert(n<=data.size());return OpenSslCrypto{}.sha256(data.data(),n,d);}
};
using R=TransferResult;
int main(int argc,char **argv){
  assert(argc==4);const auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);
  assert(image.size()==2*BLOCK_SIZE+37&&pub.size()==65);
  OpenSslCrypto crypto;Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
  auto begin=[&](TransferReceiver &r,Store &s){return r.begin(manifest.data(),manifest.size(),policy,crypto,s);};
  auto send=[&](TransferReceiver &r,Store &s,uint32_t i){const auto off=i*CHUNK_SIZE;return r.receive(i,image.data()+off,std::min<size_t>(CHUNK_SIZE,image.size()-off),s);};
  auto block=[&](TransferReceiver &r,Store &s,unsigned b){for(unsigned i=0;i<31;++i)assert(send(r,s,b*32+i)==R::Ok);return send(r,s,b*32+31);};
  Store s(image.size());TransferReceiver r;
  auto bad=manifest;bad.back()^=1;assert(r.begin(bad.data(),bad.size(),policy,crypto,s)==R::Unauthorized&&!s.present&&s.writes==0);
  assert(begin(r,s)==R::Ok&&begin(r,s)==R::Busy&&r.finish(s)==R::Incomplete);
  assert(r.receive(UINT32_MAX,image.data(),128,s)==R::InvalidChunk&&r.receive(0,nullptr,128,s)==R::InvalidChunk&&r.receive(0,image.data(),127,s)==R::InvalidChunk);
  assert(send(r,s,32)==R::OutsideWindow);assert(send(r,s,5)==R::Ok&&send(r,s,5)==R::Duplicate);
  std::array<uint8_t,128> altered{};std::copy_n(image.data()+5*128,128,altered.begin());altered[0]^=1;
  assert(r.receive(5,altered.data(),128,s)==R::Conflict&&r.progress().received_mask==(1u<<5)&&s.writes==0);
  // Uncommitted RAM lost on restart. Durable offset remains zero.
  TransferReceiver a;assert(begin(a,s)==R::Ok&&a.progress().received_mask==0);
  for(int i=31;i>=0;--i)assert(send(a,s,unsigned(i))==(i?R::Ok:R::BlockCommitted));
  assert(a.progress().committed==4096&&s.writes==1&&send(a,s,5)==R::Duplicate&&a.receive(5,altered.data(),128,s)==R::Conflict);
  std::cout<<"PASS: signed admission, strict lengths/window, out-of-order chunks, duplicate/conflict and volatile restart\n";
  // Crash after data write, before checkpoint; rewrite only uncommitted block.
  s.save_error=true;assert(block(a,s,1)==R::StorageError&&!a.active());s.save_error=false;
  TransferReceiver b;assert(begin(b,s)==R::Ok&&b.progress().committed==4096);
  s.write_error=true;assert(block(b,s,1)==R::StorageError);s.write_error=false;
  TransferReceiver c;assert(begin(c,s)==R::Ok&&c.progress().committed==4096);
  s.save_then_error=true;assert(block(c,s,1)==R::StorageError);s.save_then_error=false;
  TransferReceiver d;assert(begin(d,s)==R::Ok&&d.progress().committed==8192&&d.progress().required_mask==1);
  assert(d.receive(64,image.data()+8192,36,s)==R::InvalidChunk);
  assert(send(d,s,64)==R::BlockCommitted&&d.progress().committed==image.size()&&d.progress().required_mask==0);
  assert(d.finish(s)==R::Verified&&d.verified()&&s.data==image);
  TransferReceiver e;assert(begin(e,s)==R::Ok&&!e.verified()&&e.finish(s)==R::Verified);
  s.data[123]^=1;assert(e.finish(s)==R::HashMismatch&&!e.verified()&&!e.active());s.data[123]^=1;
  std::cout<<"PASS: torn write, failed checkpoint, ambiguous committed checkpoint, partial final chunk and full hash on restart\n";
  auto cp=s.cp;s.cp[12]^=1;TransferReceiver f;assert(begin(f,s)==R::CheckpointInvalid);s.cp=cp;
  Digest id{};uint32_t offset=0;assert(decode_checkpoint(cp,id,offset));s.cp=encode_checkpoint(id,1);assert(begin(f,s)==R::CheckpointInvalid);s.cp=encode_checkpoint(id,UINT32_MAX);assert(begin(f,s)==R::CheckpointInvalid);
  id[0]^=1;s.cp=encode_checkpoint(id,0);assert(begin(f,s)==R::DifferentImage);s.cp=cp;s.load_error=true;assert(begin(f,s)==R::StorageError);s.load_error=false;
  assert(begin(f,s)==R::Ok);s.hash_error=true;assert(f.finish(s)==R::StorageError&&!f.verified());s.hash_error=false;
  std::cout<<"PASS: checkpoint corruption, wrong identity, invalid offsets, storage errors fail closed\n";
  // Randomized restarts between chunks, bounded retries and shuffled delivery.
  std::mt19937 rng(80102);unsigned restarts=0;for(unsigned trial=0;trial<100;++trial){Store st(image.size());auto rx=std::make_unique<TransferReceiver>();assert(begin(*rx,st)==R::Ok);
    for(unsigned bidx=0;bidx<2;++bidx){std::array<unsigned,32> order{};std::iota(order.begin(),order.end(),bidx*32);std::shuffle(order.begin(),order.end(),rng);
      unsigned resets=0;for(unsigned j=0;j<32;++j){if(j<24&&resets<10&&rng()%8==0){++restarts;++resets;rx=std::make_unique<TransferReceiver>();assert(begin(*rx,st)==R::Ok);j=0;}
        auto res=send(*rx,st,order[j]);assert(res==(j==31?R::BlockCommitted:R::Ok));assert(send(*rx,st,order[j])==R::Duplicate);}}
    assert(send(*rx,st,64)==R::BlockCommitted&&rx->finish(st)==R::Verified&&st.data==image&&st.writes==3&&st.saves==4);}
  std::cout<<"PASS: 100 randomized transfers, "<<restarts<<" restarts, exactly three durable blocks per image; receiver size "<<sizeof(TransferReceiver)<<" bytes\n";
}
