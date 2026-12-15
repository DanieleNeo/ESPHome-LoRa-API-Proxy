#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_transfer.h"
#include "ota_lzma_host.h"
#include <cstring>
using R=TransferResult;
struct Store {
 std::vector<uint8_t> data;Checkpoint cp{};bool present=false,fail_save=false;unsigned writes=0;
 explicit Store(size_t n):data(n,0xff){}
 uint32_t image_size()const{return uint32_t(data.size());}
 LoadCheckpoint load(Checkpoint &c){if(!present)return LoadCheckpoint::Missing;c=cp;return LoadCheckpoint::Present;}
 bool save(const Checkpoint &c){if(fail_save)return false;cp=c;present=true;return true;}
 bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&off+n<=data.size());++writes;std::copy_n(p,n,data.begin()+off);return true;}
 bool read(uint32_t off,uint8_t *p,size_t n){if(off>data.size()||n>data.size()-off)return false;std::copy_n(data.data()+off,n,p);return true;}
 bool hash_image(uint32_t n,Digest &d){return n<=data.size()&&OpenSslCrypto{}.sha256(data.data(),n,d);}
};
int main(int argc,char **argv){
 assert(argc==6);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]),old=read(argv[4]),package=read(argv[5]);
 assert(package.size()>=48&&std::memcmp(package.data(),"LAPDLT01",8)==0&&read_le(package.data()+12,4)==image.size());
 const bool differential=read_le(package.data()+8,4)!=0;assert(!differential||read_le(package.data()+8,4)==old.size());
 Store base(old.size()),dst(image.size());base.data=old;Digest id{};std::copy_n(package.data()+16,32,id.begin());DeltaBase identity;
 auto wrong=id;wrong[0]^=1;assert(!identity.open(base,uint32_t(old.size()),wrong));assert(!identity.open(base,uint32_t(old.size()-1),id));if(differential)assert(identity.open(base,uint32_t(old.size()),id));else assert(!nonzero(id));
 OpenSslCrypto crypto;Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};assert(pub.size()==65);std::copy(pub.begin(),pub.end(),policy.public_key.begin());
 auto rx=std::make_unique<TransferReceiver>();auto begin=[&]{assert(rx->begin(manifest.data(),manifest.size(),policy,crypto,dst)==R::Ok);};begin();HostLzma dec;std::array<uint8_t,4096> scratch{};
 size_t pos=48;uint32_t off=0;unsigned resets=0;std::array<unsigned,5> counts{};
 while(off<image.size()){
  assert(package.size()-pos>=5);const size_t n=read_le(package.data()+pos,2),z=read_le(package.data()+pos+2,2);const auto codec=UpdateCodec(package[pos+4]);pos+=5;
  assert(n==std::min<size_t>(BLOCK_SIZE,image.size()-off)&&z<=package.size()-pos&&unsigned(codec)<counts.size());++counts[unsigned(codec)];
  auto accept=[&]{return rx->receive_update(off,codec,package.data()+pos,z,dst,base,identity,dec,scratch.data(),scratch.size());};
  if(off==0){const uint8_t bad[]={1,1,0,255,255,255,255};assert(rx->receive_update(off,UpdateCodec::Delta,bad,sizeof(bad),dst,base,identity,dec,scratch.data(),scratch.size())==R::InvalidChunk&&dst.writes==0);dst.fail_save=true;assert(accept()==R::StorageError);dst.fail_save=false;rx=std::make_unique<TransferReceiver>();begin();assert(rx->progress().committed==0);}
  if(codec==UpdateCodec::Lzma){
    std::array<uint8_t,4096> output{};std::vector<uint8_t> extra(package.begin()+pos,package.begin()+pos+z);extra.push_back(0);
    assert(dec.decode(package.data()+pos,z,output.data(),n));
    assert(!dec.decode(package.data()+pos,z-1,output.data(),n));
    assert(!dec.decode(extra.data(),extra.size(),output.data(),n));
    if(n>1)assert(!dec.decode(package.data()+pos,z,output.data(),n-1));
  }
  assert(accept()==R::BlockCommitted);off+=uint32_t(n);pos+=z;
  if((off/BLOCK_SIZE)%7==1){rx=std::make_unique<TransferReceiver>();begin();if(differential)assert(identity.open(base,uint32_t(old.size()),id));assert(rx->progress().committed==off);++resets;}
 }
 assert(pos==package.size()&&rx->finish(dst)==R::Verified&&dst.data==image&&base.data==old);
 if(differential){assert(counts[3]||counts[4]);}else{assert(!counts[3]&&!counts[4]&&counts[2]);}dst.data[123]^=1;assert(rx->finish(dst)==R::HashMismatch);
 std::cout<<"PASS: signed delta reconstructed "<<off<<" bytes, package "<<package.size()<<"; codec counts raw="<<counts[0]<<" lzma="<<counts[2]<<" delta="<<counts[3]<<" delta-lzma="<<counts[4]<<"; "<<resets<<" restarts; base unchanged; host decoder peak requested heap "<<dec.peak<<" bytes\n";
 std::array<uint8_t,4098> guard{};guard.front()=0x5a;guard.back()=0xa5;std::mt19937 rng(806);std::array<uint8_t,4096> input{};
 for(unsigned i=0;i<10000;++i){size_t n=1+rng()%128,expected=1+rng()%4096;for(size_t j=0;j<n;++j)input[j]=uint8_t(rng());decode_delta(input.data(),n,guard.data()+1,expected,identity,base);dec.decode(input.data(),n,guard.data()+1,expected);assert(guard.front()==0x5a&&guard.back()==0xa5&&dec.used==0);}
 std::cout<<"PASS: 10000 malformed delta and LZMA inputs; exact stream length/EOS; guarded output, no retained decoder allocations\n";
 // Exact LZMA stream: trailing, truncated, too-small output rejected.
 const uint8_t data[]={0,32,239,251,191,254,163,176,185,160,0}; // malformed or short stream
 assert(!dec.decode(data,sizeof(data),guard.data()+1,4096));
 Store other(old.size());other.data=old;assert(!identity.matches(other));
}
