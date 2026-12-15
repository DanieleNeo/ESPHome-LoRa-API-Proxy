// RC1 deterministic persistence fault injection and randomized fragmented delivery.
#include "../components/lora_api_wire/runtime_airtime.h"
#include "../components/lora_api_wire/epoch.h"
#include <cassert>
#include <iostream>
#include <map>
#include <random>
using namespace esphome::lora_api_wire;
static bool fail_commit=false, fail_after_commit=false, fail_write=false, fail_open=false;
static std::map<std::string,Bytes> durable, staged;
static std::string ns;
int nvs_open(const char *n,int,nvs_handle_t *h){if(fail_open)return ESP_FAIL;ns=n;staged.clear();*h=1;return ESP_OK;}
int nvs_get_blob(nvs_handle_t,const char *k,void *v,size_t *len){auto it=durable.find(ns+"/"+k);if(it==durable.end())return ESP_ERR_NVS_NOT_FOUND;if(*len<it->second.size())return ESP_FAIL;*len=it->second.size();std::memcpy(v,it->second.data(),*len);return ESP_OK;}
int nvs_set_blob(nvs_handle_t,const char *k,const void *v,size_t len){if(fail_write)return ESP_FAIL;auto p=static_cast<const uint8_t*>(v);staged[ns+"/"+k]=Bytes(p,p+len);return ESP_OK;}
int nvs_get_u32(nvs_handle_t h,const char *k,uint32_t *v){uint8_t b[4];size_t n=4;auto e=nvs_get_blob(h,k,b,&n);if(e==ESP_OK){if(n!=4)return ESP_FAIL;*v=get32(b);}return e;}
int nvs_set_u32(nvs_handle_t h,const char *k,uint32_t v){Bytes b;put32(b,v);return nvs_set_blob(h,k,b.data(),b.size());}
int nvs_commit(nvs_handle_t){if(fail_commit)return ESP_FAIL;for(auto &p:staged)durable[p.first]=p.second;staged.clear();return fail_after_commit?ESP_FAIL:ESP_OK;}
void nvs_close(nvs_handle_t){staged.clear();}
int main(){
 uint32_t epoch=99;assert(reserve_epoch("epoch",epoch)&&epoch==1);
 for(bool *fault:{&fail_open,&fail_write,&fail_commit}){*fault=true;assert(!reserve_epoch("epoch",epoch)&&epoch==0);*fault=false;}
 assert(reserve_epoch("epoch",epoch)&&epoch==2);Bytes max;put32(max,UINT32_MAX);durable["epoch/epoch"]=max;assert(!reserve_epoch("epoch",epoch)&&epoch==0);
 std::cout<<"PASS: epoch failure at open/write/commit, no exposed uncommitted epoch, monotonic restore, exhaustion\n";
 SnapshotWatermark w;assert(w.restore());Header h{{1,2,3,4,5,6},1,1,0,1,4};Header invalid=h;invalid.boot=0;assert(!w.can_pair(invalid)&&!w.allows(invalid));invalid=h;invalid.seq=0;assert(!w.can_pair(invalid)&&!w.allows(invalid));
 Assembly a;Bytes out,body{1,2,3};assert(a.accept(h,body,0,out));fail_commit=true;assert(!w.commit(h));a.retry_uncommitted();assert(w.allows(h));fail_commit=false;assert(a.accept(h,body,1,out)&&w.commit(h));assert(!w.allows(h)&&!a.accept(h,body,2,out));SnapshotWatermark reboot;assert(reboot.restore()&&!reboot.allows(h));
 DurableAirtimeBudget budget;assert(budget.restore("air",0));fail_commit=true;assert(!budget.reserve(1,194)&&budget.used==0);fail_commit=false;assert(budget.reserve(2,194));DurableAirtimeBudget again;assert(again.restore("air",0)&&again.used>=budget.used);
 std::cout<<"PASS: snapshot commit failure/retry/reboot replay rejection; invalid epochs/sequences; airtime commit failure denies TX\n";
 using namespace esphome::lora_api_wire::ota;
 // Migrate the actual old namespace, not a second debt ledger.
 DurableAirtimeBudget old;assert(old.restore("runtime_air",0));assert(old.reserve(0,194));
 RuntimeAirtime live;assert(live.restore("runtime_air",1)&&live.used>=old.used);
 const auto initial=live.used,cost=phy_airtime_ms(183,live.phy);
 assert(!live.reserve_ota(1,183,AirtimeMode::Normal,true,ALL_CHANNELS)&&live.used==initial);
 assert(!live.reserve_ota(1,183,AirtimeMode::Fast,false,ALL_CHANNELS));
 assert(!live.reserve_ota(1,183,AirtimeMode::Laboratory,false,ALL_CHANNELS));
 unsigned ota_count=0;while(live.reserve_ota(1,183,AirtimeMode::Normal,false,ALL_CHANNELS))++ota_count;
 assert(ota_count==(28800-initial)/cost&&live.reserve(1,54));
 const auto used=live.used;live.phy.khz=869525;assert(!live.reserve_ota(1,183,AirtimeMode::Fast,false,ALL_CHANNELS));assert(live.reserve_ota(1,183,AirtimeMode::Normal,false,ALL_CHANNELS));
 RuntimeAirtime restarted;assert(restarted.restore("runtime_air",2)&&restarted.used>=used);
 restarted.allow_lab_override(true);assert(restarted.set_override(true,2));
 assert(!restarted.reserve_ota(2,183,AirtimeMode::Normal,false,ALL_CHANNELS));
 assert(restarted.reserve_ota(2,183,AirtimeMode::Laboratory,false,ALL_CHANNELS));
 assert(!restarted.reserve_ota(1800002,183,AirtimeMode::Laboratory,false,ALL_CHANNELS));
 RuntimeAirtime broken;assert(broken.restore("runtime_fault",0));fail_commit=true;assert(!broken.reserve_ota(0,183,AirtimeMode::Normal,false,ALL_CHANNELS)&&broken.used==0);fail_commit=false;
 assert(broken.reserve_ota(0,183,AirtimeMode::Normal,false,ALL_CHANNELS));
 std::cout<<"PASS: atomic runtime ledger migrates legacy debt, separate bands, ordinary/OTA reserve, reboot, laboratory expiry, NVS failure\n";
 RuntimeAirtime fast;assert(fast.restore("runtime_fast",0));
 assert(!fast.set_fast_limit(360001)&&!fast.set_fast_limit(35000));
 assert(fast.set_fast_limit(360000)&&!fast.fast_allowed(ALL_CHANNELS));
 assert(fast.reserve(0,194));const auto low_debt=fast.used;
 fast.phy.khz=869525;assert(fast.fast_allowed(ALL_CHANNELS)&&fast.effective_limit(0)==360000&&fast.used==0);
 assert(!fast.reserve_ota(0,186,AirtimeMode::Fast,true,ALL_CHANNELS));
 assert(!fast.reserve_ota(0,186,AirtimeMode::Fast,false,BOOTSTRAP_ONLY));
 unsigned high_count=0;while(fast.reserve_ota(0,186,AirtimeMode::Fast,false,ALL_CHANNELS))++high_count;
 assert(high_count==288000/phy_airtime_ms(186,fast.phy));
 assert(!fast.reserve_ota(0,186,AirtimeMode::Normal,false,ALL_CHANNELS)&&fast.reserve(0,54));
 const auto high_debt=fast.used;fast.phy.khz=868300;
 assert(fast.effective_limit(0)==36000&&fast.used==low_debt&&fast.reserve(0,54));
 RuntimeAirtime fast_reboot;assert(fast_reboot.restore("runtime_fast",1)&&fast_reboot.used>=low_debt&&fast_reboot.used<36000);
 assert(fast_reboot.set_fast_limit(360000)&&fast_reboot.reserve(1,54));fast_reboot.phy.khz=869525;
 assert(fast_reboot.effective_limit(1)==360000&&fast_reboot.used>=high_debt);
 assert(!fast_reboot.reserve_ota(1,186,AirtimeMode::Fast,false,ALL_CHANNELS)&&fast_reboot.reserve(1,54));
 assert(fast_reboot.set_fast_limit(0)&&!fast_reboot.reserve(1,54));
 assert(fast_reboot.set_fast_limit(360000));fast_reboot.allow_lab_override(true);
 assert(!fast_reboot.fast_allowed(ALL_CHANNELS)&&!fast_reboot.reserve_ota(1,186,AirtimeMode::Fast,false,ALL_CHANNELS));
 assert(fast_reboot.set_override(true,1)&&fast_reboot.reserve_ota(1,186,AirtimeMode::Laboratory,false,ALL_CHANNELS));
 fast_reboot.allow_lab_override(false);fast_reboot.phy.bw=250;
 assert(!fast_reboot.fast_allowed(ALL_CHANNELS)&&!fast_reboot.reserve_ota(1,186,AirtimeMode::Fast,false,ALL_CHANNELS));
 fast_reboot.phy.bw=125;fast_reboot.expire(3604001);assert(fast_reboot.used==0&&fast_reboot.reserve_ota(3604001,186,AirtimeMode::Fast,false,ALL_CHANNELS));
 // An ambiguous/corrupt migration never starts with an empty budget.
 RuntimeAirtime migrate;durable["migrate/airtime"]={0,0,0,0};Bytes legacy;put32(legacy,270000);durable["migrate/airtime"]=legacy;fail_commit=true;assert(!migrate.restore("migrate",2));fail_commit=false;assert(migrate.restore("migrate",2)&&migrate.used==270000);migrate.phy.khz=869525;assert(migrate.effective_limit(2)==36000&&migrate.used==270000);durable["migrate/airtime_v2"][0]^=1;RuntimeAirtime corrupt;assert(!corrupt.restore("migrate",3));
 // A failed refresh may already have persisted a smaller ceiling. The
 // next admission MUST rewrite the checkpoint, even if old RAM ceiling fits.
 RuntimeAirtime ambiguous;assert(ambiguous.restore("ambiguous",0)&&ambiguous.reserve(0,194));
 fail_after_commit=true;ambiguous.refresh(3604001);assert(get32(durable["ambiguous/airtime_v2"].data()+4)==0);
 fail_after_commit=false;assert(ambiguous.reserve(3604002,194));RuntimeAirtime after;assert(after.restore("ambiguous",1)&&after.used>=ambiguous.used);
 // Switching to a non-EU/lab profile cannot create fresh airtime credit.
 RuntimeAirtime modes;assert(modes.restore("modes",0)&&modes.set_fast_limit(360000));assert(modes.reserve(0,194));modes.phy.khz=869525;assert(modes.reserve(0,194));modes.set_eu(false);assert(modes.remaining(0)==36000-2*phy_airtime_ms(194,modes.phy));modes.allow_lab_override(true);assert(modes.set_override(true,0)&&modes.reserve(0,194));modes.allow_lab_override(false);modes.set_eu(true);assert(modes.remaining(0)==36000-2*phy_airtime_ms(194,modes.phy));
 std::cout<<"PASS: ambiguous lowering checkpoint forced rewrite, mixed policy and aggregate laboratory debt, runtime ledger size "<<sizeof(RuntimeAirtime)<<" bytes\n";
 std::cout<<"PASS: FAST independent bands, "<<high_count<<" high-band frames, immediate low-band return, atomic reboot/migration, corrupt record rejected\n";

 // A timed-out incomplete assembly frees its storage without reopening older sequences.
 Header partial=h;partial.seq=2;partial.count=8;Bytes chunk(CHUNK,7);assert(!a.accept(partial,chunk,10,out)&&a.buffer.size()==1280);a.release_expired(10011);assert(a.buffer.capacity()==0&&a.mask==0&&!a.accept(h,body,10012,out));
 for(unsigned i=0;i<8;i++){partial.index=i;assert(a.accept(partial,chunk,10020+i,out)==(i==7));}assert(out.size()==1280);
 // Wrap-around expiration uses unsigned differences.
 Assembly wrapped;partial.index=0;assert(!wrapped.accept(partial,chunk,UINT32_MAX-5000,out));wrapped.release_expired(5001);assert(wrapped.buffer.capacity()==0);
 std::cout<<"PASS: timeout buffer reclamation, replay floor retained, same-sequence retry and millis wrap\n";
 std::mt19937 rng(0x60001);unsigned dropped=0,duplicates=0,complete=0;std::array<Assembly,8> peers{};
 for(uint32_t seq=1;seq<=1000;seq++)for(unsigned slot=0;slot<8;slot++){
  const uint8_t n=1+rng()%8;const size_t tail=1+rng()%CHUNK;Bytes original((n-1)*CHUNK+tail);for(auto &v:original)v=uint8_t(rng());std::vector<uint8_t> order;for(uint8_t i=0;i<n;i++)order.push_back(i);bool delivered=false;uint32_t t=seq*100;
  for(unsigned attempt=0;attempt<12&&!delivered;attempt++){std::shuffle(order.begin(),order.end(),rng);for(auto i:order){if(rng()%5==0){++dropped;continue;}Header f{{1,2,3,4,5,uint8_t(slot)},1,seq,i,n,4};const auto off=size_t(i)*CHUNK;Bytes p(original.begin()+off,original.begin()+std::min(off+CHUNK,original.size()));if(peers[slot].accept(f,p,t++,out)){assert(!delivered&&out==original);delivered=true;++complete;}if(rng()%3==0){++duplicates;assert(!peers[slot].accept(f,p,t++,out));}}}
  assert(delivered);
 }
 std::cout<<"PASS: "<<complete<<" randomized eight-peer fragmented messages; dropped="<<dropped<<", duplicated="<<duplicates<<"; byte-identical single delivery\n";
}
