// Linux-only reference test adapter, not an ESP32 implementation.
#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_transfer.h"
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <string>
#include <sys/stat.h>
using R=TransferResult;
struct DiskStore {
  std::string dir,mode;int fd=-1;
  DiskStore(std::string path,std::string m):dir(std::move(path)),mode(std::move(m)){fd=open((dir+"/inactive.bin").c_str(),O_RDWR|O_CREAT,0600);assert(fd>=0);}
  ~DiskStore(){close(fd);}
  LoadCheckpoint load(Checkpoint &c){int f=open((dir+"/checkpoint").c_str(),O_RDONLY);if(f<0)return errno==ENOENT?LoadCheckpoint::Missing:LoadCheckpoint::Error;
    uint8_t extra=0;const auto n=::read(f,c.data(),c.size());const auto e=::read(f,&extra,1);close(f);return n==ssize_t(c.size())&&e==0?LoadCheckpoint::Present:LoadCheckpoint::Error;}
  bool save(const Checkpoint &c){const std::string temp=dir+"/checkpoint.tmp",dest=dir+"/checkpoint";
    int f=open(temp.c_str(),O_WRONLY|O_CREAT|O_TRUNC,0600);if(f<0)return false;
    bool ok=::write(f,c.data(),c.size())==ssize_t(c.size())&&fsync(f)==0;ok=close(f)==0&&ok;if(!ok)return false;
    if(rename(temp.c_str(),dest.c_str())!=0)return false;
    f=open(dir.c_str(),O_DIRECTORY|O_RDONLY);if(f<0)return false;ok=fsync(f)==0;close(f);
    if(ok&&mode=="after_checkpoint"&&read_le(c.data()+36,4)!=0)_exit(77);
    return ok;
  }
  bool write_block(uint32_t off,const uint8_t *p,size_t n){assert(off%BLOCK_SIZE==0&&n<=BLOCK_SIZE);
    if(mode=="partial_write"){assert(pwrite(fd,p,n/2,off)==ssize_t(n/2)&&fsync(fd)==0);_exit(77);}
    const bool ok=pwrite(fd,p,n,off)==ssize_t(n)&&fsync(fd)==0;
    if(ok&&mode=="after_write")_exit(77);
    return ok;
  }
  bool read(uint32_t off,uint8_t *p,size_t n){return pread(fd,p,n,off)==ssize_t(n);}
  bool hash_image(uint32_t n,Digest &d){std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(),EVP_MD_CTX_free);if(!ctx||EVP_DigestInit_ex(ctx.get(),EVP_sha256(),nullptr)!=1)return false;
    std::array<uint8_t,4096> buf{};uint32_t off=0;while(off<n){const auto len=std::min<uint32_t>(buf.size(),n-off);if(!read(off,buf.data(),len)||EVP_DigestUpdate(ctx.get(),buf.data(),len)!=1)return false;off+=len;}
    unsigned len=0;return EVP_DigestFinal_ex(ctx.get(),d.data(),&len)==1&&len==d.size();}
};
int main(int argc,char **argv){assert(argc==7);auto manifest=read(argv[1]),pub=read(argv[2]),image=read(argv[3]);assert(pub.size()==65);
  DiskStore s(argv[4],argv[5]);const unsigned expected=std::stoul(argv[6]);OpenSslCrypto crypto;
  Policy policy{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,uint32_t(image.size()),true};std::copy(pub.begin(),pub.end(),policy.public_key.begin());
  TransferReceiver r;assert(r.begin(manifest.data(),manifest.size(),policy,crypto,s)==R::Ok&&r.progress().committed==expected);
  for(uint32_t off=expected;off<image.size();){const auto n=std::min<size_t>(CHUNK_SIZE,image.size()-off);const auto result=r.receive(off/CHUNK_SIZE,image.data()+off,n,s);assert(result==R::Ok||result==R::BlockCommitted);off+=n;
    if(s.mode=="one_block"&&result==R::BlockCommitted)return 0;}
  assert(r.finish(s)==R::Verified);std::cout<<"PASS: process reopened at "<<expected<<" bytes; full persisted SHA-256 verified ("<<image.size()<<" bytes)\n";
}
