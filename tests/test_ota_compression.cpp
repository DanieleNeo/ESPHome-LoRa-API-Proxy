#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_transfer.h"
#include <lz4.h>
#include <cstring>
using R=TransferResult;
struct Store {
 std::vector<uint8_t> data;Checkpoint cp{};bool present=false,fail_save=false;unsigned writes=0;
 explicit Store(size_t n):data(n,0xff){}
 LoadCheckpoint load(Checkpoint &c){if(!present)return LoadCheckpoint::Missing;c=cp;return LoadCheckpoint::Present;}
 bool save(const Checkpoint &c){if(fail_save)return false;cp=c;present=true;return true;}
 bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&off+n<=data.size());++writes;std::copy_n(p,n,data.begin()+off);return true;}
 bool read(uint32_t off,uint8_t *p,size_t n){assert(off+n<=data.size());std::copy_n(data.data()+off,n,p);return true;}
 bool hash_image(uint32_t n,Digest &d){return OpenSslCrypto{}.sha256(data.data(),n,d);}
};
int main(int argc,char **argv){
 assert(argc==5);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]),package=read(argv[4]);
 assert(package.size()>=12&&std::memcmp(package.data(),"LAPCMP01",8)==0&&read_le(package.data()+8,4)==image.size());
 OpenSslCrypto crypto;Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};assert(pub.size()==65);std::copy(pub.begin(),pub.end(),policy.public_key.begin());
 Store s(image.size());auto rx=std::make_unique<TransferReceiver>();auto begin=[&]{assert(rx->begin(manifest.data(),manifest.size(),policy,crypto,s)==R::Ok);};begin();
 size_t pos=12;uint32_t off=0;unsigned raw=0,packed=0,resets=0;
 while(off<image.size()){
  assert(package.size()-pos>=5);const size_t n=read_le(package.data()+pos,2),z=read_le(package.data()+pos+2,2);const auto codec=BlockCodec(package[pos+4]);pos+=5;
  assert(n==std::min<size_t>(BLOCK_SIZE,image.size()-off)&&z<=package.size()-pos);
  if(codec==BlockCodec::Raw)++raw;else ++packed;
  if(off==0){assert(rx->receive_packed(1,codec,package.data()+pos,z,s)==R::OutsideWindow);assert(rx->receive_packed(0,BlockCodec(255),package.data()+pos,z,s)==R::InvalidChunk&&s.writes==0);assert(rx->receive(0,image.data(),128,s)==R::Ok);assert(rx->receive_packed(0,codec,package.data()+pos,z,s)==R::Busy&&s.writes==0);rx=std::make_unique<TransferReceiver>();begin();s.fail_save=true;assert(rx->receive_packed(0,codec,package.data()+pos,z,s)==R::StorageError);s.fail_save=false;rx=std::make_unique<TransferReceiver>();begin();assert(rx->progress().committed==0);}
  assert(rx->receive_packed(off,codec,package.data()+pos,z,s)==R::BlockCommitted);off+=uint32_t(n);pos+=z;
  if((off/BLOCK_SIZE)%7==1){rx=std::make_unique<TransferReceiver>();begin();assert(rx->progress().committed==off);++resets;}
 }
 assert(pos==package.size()&&rx->finish(s)==R::Verified&&s.data==image&&raw&&packed);
 s.data[123]^=1;assert(rx->finish(s)==R::HashMismatch);
 std::cout<<"PASS: signed compressed package reconstructed "<<off<<" bytes; "<<raw<<" raw, "<<packed<<" LZ4 sectors; "<<resets<<" restarts, failed checkpoint recovered, SHA-256 rejection after corruption; receiver "<<sizeof(TransferReceiver)<<" bytes\n";
 std::mt19937 rng(805);std::array<uint8_t,4096> input{},output{};std::array<char, LZ4_COMPRESSBOUND(4096)> enc{};unsigned valid=0;
 for(unsigned trial=0;trial<6000;++trial){const int n=1+int(rng()%4096);for(int i=0;i<n;++i)input[i]=trial%2?uint8_t(rng()):uint8_t(i%(1+trial%64));const int z=LZ4_compress_default(reinterpret_cast<const char*>(input.data()),enc.data(),n,enc.size());assert(z>0);if(z<n){++valid;assert(decode_block(BlockCodec::Lz4,reinterpret_cast<const uint8_t*>(enc.data()),z,output.data(),n)&&std::equal(input.begin(),input.begin()+n,output.begin()));}else assert(decode_block(BlockCodec::Raw,input.data(),n,output.data(),n)&&std::equal(input.begin(),input.begin()+n,output.begin()));}
 // Malformed input, output guard and comparison to reference decoder if accepted.
 std::array<uint8_t,4098> guard{};guard.front()=0x5a;guard.back()=0xa5;
 for(unsigned trial=0;trial<20000;++trial){const size_t n=1+rng()%256,expected=n+1+rng()%(4096-n);for(size_t i=0;i<n;++i)input[i]=uint8_t(rng());bool ok=decode_block(BlockCodec::Lz4,input.data(),n,guard.data()+1,expected);assert(guard.front()==0x5a&&guard.back()==0xa5);if(ok){const int v=LZ4_decompress_safe(reinterpret_cast<const char*>(input.data()),reinterpret_cast<char*>(output.data()),n,expected);assert(v==int(expected)&&std::equal(output.begin(),output.begin()+expected,guard.begin()+1));}}
 const uint8_t zero_offset[]={0x10,0x41,0,0,0x50,1,2,3,4,5};assert(!decode_block(BlockCodec::Lz4,zero_offset,sizeof(zero_offset),output.data(),16));
 const uint8_t truncated[]={0xf0,255};assert(!decode_block(BlockCodec::Lz4,truncated,sizeof(truncated),output.data(),4096));
 std::cout<<"PASS: 6000 reference compression round trips ("<<valid<<" compressed), 20000 malformed inputs, zero-distance and truncated extension\n";
}
