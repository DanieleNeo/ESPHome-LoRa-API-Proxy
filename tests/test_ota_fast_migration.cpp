#include "../components/lora_api_wire/ota_fast_migration.h"
#include <cassert>
#include <iostream>
using namespace esphome::lora_api_wire;
using namespace esphome::lora_api_wire::ota;
struct Store{FastRecord r{};bool present=false,fail=false,ambiguous=false;JobLoad load(FastRecord &out){if(!present)return JobLoad::Missing;out=r;return JobLoad::Present;}bool save(const FastRecord &in){if(!fail||ambiguous){r=in;present=true;}return !fail;}};
struct Gateway{Phy current{},requested{};bool busy=false,allow=true,online=true,verified=true,refuse=false;unsigned calls=0;
 Phy active_phy()const{return current;}bool migrating()const{return busy;}bool fast_profile_eligible(const Phy &p)const{return allow&&p.valid()&&p.khz==869525;}bool ota_migration_ready()const{return online&&!busy;}bool ota_migration_verified()const{return verified;}
 bool request_profile(const Phy &p){++calls;if(refuse||busy||!online)return false;requested=p;busy=true;return true;}void complete(bool ok){assert(busy);busy=false;verified=ok;if(ok)current=requested;}
};
int main(){
 Store s;Gateway g;FastMigration f(s,g);unsigned stops=0;auto stop=[&](){++stops;};assert(f.recover()&&f.state()==FastState::Idle);
 assert(!f.begin(0,0,true)&&!f.begin(0,100,false)&&!f.begin(0,FastMigration<Store,Gateway>::MAX_LEASE_MS+1,true));g.allow=false;assert(!f.begin(0,60000,true)&&!s.present);g.allow=true;
 s.fail=true;assert(!f.begin(0,60000,true)&&g.calls==0&&f.state()==FastState::Blocked);s.fail=false;assert(f.recover());
 s.fail=s.ambiguous=true;assert(!f.begin(0,60000,true)&&g.calls==0&&f.state()==FastState::Blocked);s.fail=false;assert(f.recover()&&f.state()==FastState::Recovery);assert(f.finish(0,true));f.poll(0,stop);assert(f.state()==FastState::Idle);
 const uint32_t at=UINT32_MAX-200;assert(f.begin(at,60000,true));FastIntent i{};assert(decode_fast(s.r,i)&&i.pending&&i.origin==Phy{}&&i.target.khz==869525);for(size_t n=0;n<s.r.size();n++){auto bad=s.r;bad[n]^=1;assert(!decode_fast(bad,i));}
 assert(!f.ready(at));g.complete(true);f.poll(at+100,stop);assert(f.ready(at+100));assert(!f.ready(at+60000));g.online=false;f.poll(at+60000,stop);assert(f.state()==FastState::Returning&&g.calls==1);g.online=true;g.refuse=true;f.poll(at+60001,stop);assert(g.calls==2&&!g.busy);f.poll(at+60002,stop);assert(g.calls==2);g.refuse=false;f.poll(at+70001,stop);assert(g.busy&&g.calls==3);g.complete(true);f.poll(at+70002,stop);assert(f.state()==FastState::Idle&&decode_fast(s.r,i)&&!i.pending);
 assert(f.begin(1,60000,true));g.complete(true);f.poll(2,stop);assert(f.ready(2));FastMigration reboot(s,g);assert(reboot.recover()&&reboot.state()==FastState::Recovery&&!reboot.ready(0));reboot.poll(0,stop);assert(!g.busy);assert(!reboot.finish(0,false)&&reboot.finish(0,true));reboot.poll(0,stop);assert(g.busy);g.complete(true);reboot.poll(1,stop);assert(reboot.state()==FastState::Idle);
 assert(reboot.begin(3,60000,true));g.complete(false);reboot.poll(4,stop);assert(reboot.state()==FastState::Idle&&!reboot.ready(4));
 assert(reboot.begin(5,60000,true));g.complete(true);g.verified=false;reboot.poll(6,stop);assert(!reboot.ready(6)&&reboot.state()==FastState::Returning&&g.busy);g.complete(true);reboot.poll(7,stop);assert(reboot.state()==FastState::Idle);
 assert(reboot.begin(8,60000,true));g.complete(true);reboot.poll(9,stop);assert(reboot.ready(9));g.allow=false;reboot.poll(10,stop);assert(reboot.state()==FastState::Returning&&g.busy);g.complete(true);reboot.poll(11,stop);assert(reboot.state()==FastState::Idle);
 std::cout<<"PASS: FAST durable intent before migration, 16 corrupt bytes, ambiguous NVS, lease rollover, offline return deferral, retry, reset recovery, incomplete migration, policy revocation\n";
}
