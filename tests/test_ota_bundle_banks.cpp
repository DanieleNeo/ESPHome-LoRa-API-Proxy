#include "ota_test_crypto.h"
#include "../components/lora_api_wire/ota_bundle_esp32.h"
using namespace esphome::lora_api_wire::ota;
struct Flash {
 static constexpr size_t CAP=128*1024;
 std::array<std::vector<uint8_t>,2> bytes{std::vector<uint8_t>(CAP,255),std::vector<uint8_t>(CAP,255)};
 unsigned calls=0,fail=0,erases=0;
 size_t capacity(unsigned b)const{return b<2?CAP:0;}
 bool erase(unsigned b,size_t o,size_t n){assert(b<2&&o%4096==0&&n==4096&&o+n<=CAP);++erases;bool ok=++calls!=fail;std::fill_n(bytes[b].begin()+o,ok?n:n/2,255);return ok;}
 bool write(unsigned b,size_t o,const uint8_t *p,size_t n){assert(b<2&&o%16==0&&n%16==0&&o+n<=CAP);bool ok=++calls!=fail;for(size_t i=0;i<(ok?n:n/2);++i){assert((bytes[b][o+i]&p[i])==p[i]);bytes[b][o+i]&=p[i];}return ok;}
 bool read(unsigned b,size_t o,uint8_t *p,size_t n){assert(b<2&&o+n<=CAP);if(++calls==fail)return false;std::copy_n(bytes[b].begin()+o,n,p);return true;}
};
struct Store{BundleSelector r{};bool present=false;int fault=0;JobLoad load(BundleSelector &x){if(fault==3)return JobLoad::Error;if(!present)return JobLoad::Missing;x=r;return JobLoad::Present;}bool save(const BundleSelector &x){if(fault==1)return false;if(fault==4)return true;r=x;present=true;return fault!=2;}};
using Upload=BankBundleUpload<Flash,Store>;
static bool publish(Upload &u,const std::vector<uint8_t>& b,const Policy &p,OpenSslCrypto &c,size_t chunk=4096){if(!u.begin(b.size(),true))return false;for(size_t i=0;i<b.size();i+=chunk)if(!u.append(i,b.data()+i,std::min(chunk,b.size()-i)))return false;return u.finish(p,c);}
static bool equals(std::shared_ptr<const PackageSource> p,const std::vector<uint8_t>& b){if(!p||p->size()!=b.size())return false;std::vector<uint8_t> v(b.size());return p->read(0,v.data(),v.size())&&v==b;}
int main(int argc,char **argv){assert(argc==4);auto a=read(argv[1]),b=read(argv[2]),pub=read(argv[3]);OpenSslCrypto c;Policy p{"esp32-s3-devkitc-1",{2,0,0,0,0,1},{},41,1024*1024,true};std::copy(pub.begin(),pub.end(),p.public_key.begin());
 Flash f;Store s;Upload u(f,s);assert(!u.recover()&&!u.begin(a.size(),true)&&!u.provision_empty(false));assert(u.provision_empty(true)&&!u.provision_empty(true)&&!u.source());assert(!u.begin(Flash::CAP+1,true)&&!u.begin(a.size(),false));
 assert(publish(u,a,p,c,113)&&equals(u.source(),a)&&u.open(p,c));auto old=u.source();assert(publish(u,b,p,c,4096)&&equals(u.source(),b)&&equals(old,a));assert(!u.begin(a.size(),true));old.reset();assert(publish(u,a,p,c,4095)&&equals(u.source(),a));
 std::cout<<"PASS: explicit provisioning, bounds, arbitrary chunk lengths, alternating publication and live source pinning\n";
 auto bad=b;bad[16+128]^=1;assert(!publish(u,bad,p,c)&&equals(u.source(),a));assert(u.begin(b.size(),true)&&!u.append(1,b.data(),1)&&equals(u.source(),a));assert(u.begin(b.size(),true)&&u.append(0,b.data(),101)&&!u.finish(p,c)&&equals(u.source(),a));
 assert(u.begin(b.size(),true)&&u.append(0,b.data(),4096));u.abort();{Upload reboot(f,s);assert(reboot.recover()&&equals(reboot.source(),a));}
 std::cout<<"PASS: bad signature, wrong offsets, incomplete finish and reset before commit retain previous bundle\n";
 // Preparation reduces upload erase calls, never changes selected bank.
 {Flash trial=f;Store journal=s;Upload v(trial,journal);assert(v.recover());
  assert(!v.preerase_next_sector(false));auto previous=v.source();
  const size_t sectors=(b.size()+4095)/4096;
  for(size_t i=0;i<sectors;i++)assert(v.preerase_next_sector(true));
  assert(v.prepared_bytes()==sectors*4096&&equals(previous,a));
  auto erases=trial.erases;assert(publish(v,b,p,c)&&trial.erases==erases&&v.prepared_bytes()==0&&equals(v.source(),b)&&equals(previous,a));
  assert(!v.preerase_next_sector(true));previous.reset();assert(v.preerase_next_sector(true));
  assert(v.begin(a.size(),true)&&!v.preerase_next_sector(true));v.abort();assert(v.prepared_bytes()==0);
  assert(v.preerase_next_sector(true));trial.fail=trial.calls+1;assert(!v.preerase_next_sector(true)&&v.prepared_bytes()==0);trial.fail=0;
  assert(v.preerase_next_sector(true));Upload reboot(trial,journal);assert(reboot.recover()&&reboot.prepared_bytes()==0&&equals(reboot.source(),b));
  auto before=trial.erases;assert(publish(reboot,a,p,c)&&trial.erases>before&&equals(reboot.source(),a));
  {Flash partial=f;Store j=s;Upload q(partial,j);assert(q.recover()&&q.preerase_next_sector(true));auto n=partial.erases;assert(publish(q,b,p,c)&&partial.erases-n==sectors-1&&equals(q.source(),b));}
  std::cout<<"PASS: "<<sectors<<" pre-erased sectors, zero upload erases, pin/abort/failure/reset safety\n";}
 unsigned total=0;{Flash trial=f;Store journal=s;Upload v(trial,journal);assert(v.recover());trial.calls=0;assert(publish(v,b,p,c));total=trial.calls;}
 for(unsigned n=1;n<=total;++n){Flash trial=f;Store journal=s;Upload v(trial,journal);assert(v.recover());trial.calls=0;trial.fail=n;assert(!publish(v,b,p,c));trial.fail=0;Upload reboot(trial,journal);assert(reboot.recover()&&equals(reboot.source(),a));}
 std::cout<<"PASS: "<<total<<" injected torn erase/write/read/validation failures retain old bank after reset\n";
 for(int fault=1;fault<=2;++fault){Flash trial=f;Store journal=s;Upload v(trial,journal);assert(v.recover());journal.fault=fault;assert(!publish(v,b,p,c)&&!v.ready()&&!v.source()&&!v.begin(a.size(),true));journal.fault=0;Upload reboot(trial,journal);assert(reboot.recover()&&equals(reboot.source(),fault==1?a:b));}
 {Flash trial=f;Store journal=s;Upload v(trial,journal);assert(v.recover());journal.fault=4;assert(!publish(v,b,p,c)&&!v.ready()&&!v.source());journal.fault=0;assert(v.recover()&&equals(v.source(),a));}
 for(size_t i=0;i<s.r.size();++i){Store journal=s;journal.r[i]^=1;Upload reboot(f,journal);assert(!reboot.recover()&&!reboot.provision_empty(true)&&!reboot.begin(a.size(),true));}
 std::cout<<"PASS: both ambiguous commit outcomes, stale readback, fail-closed selector corruption (16 bytes), no blind fallback\n";
}
