#pragma once
#include "crypto.h"
#include "channel.h"
namespace esphome::lora_api_wire {
constexpr uint8_t DISCOVERY_VERSION=3, ASSOCIATED_VERSION=4;
// The rendezvous PHY remains fixed since 0.5.0. Announce it explicitly so a client
// never silently accepts an incompatible operational profile.
struct BootstrapProfile {
 uint32_t frequency=868300000, bandwidth=125000;
 uint8_t sf=7, cr=5, preamble=8;
 Phy phy() const {return Phy{frequency/1000u,float(bandwidth)/1000.f,sf,cr,preamble};}
 void set_phy(const Phy &p){frequency=p.khz*1000u;bandwidth=uint32_t(std::lround(p.bw*1000.f));sf=p.sf;cr=p.cr;preamble=p.preamble;}
 bool supported(bool scan=false) const {
  if(frequency%1000u||bandwidth%1000u||bandwidth>250000u)return false;
  if(!scan)return phy()==Phy{};
  ChannelPlan plan(ALL_CHANNELS);if(lab_center(phy().khz))plan.add_lab(phy().khz);
  return scan_phy_allowed(phy(),plan,ALL_SCAN_PRESETS);
 }
};
enum class JoinKind:uint8_t { Request=1, Offer=2, Confirm=3, Restart=4 };
struct JoinMessage {
 JoinKind kind=JoinKind::Request;
 std::string network;
 Mac target{};
 uint32_t epoch=0,sequence=0;
 BootstrapProfile profile;
 bool scan=false; // Optional authenticated extension; legacy rendezvous frames are unchanged.
 uint32_t operating_khz=0;
 Phy operating_phy{}; // Offer-only handoff from rendezvous to an existing operating network.
};
inline bool valid_network(const std::string &n){return valid_id(n,true);}
inline Bytes encode_join(const JoinMessage &m){
 Bytes b{uint8_t(m.kind)};if(!valid_network(m.network)||!putstr(b,m.network,31))return {};
 b.insert(b.end(),m.target.begin(),m.target.end());put32(b,m.epoch);put32(b,m.sequence);
 put32(b,m.profile.frequency);put32(b,m.profile.bandwidth);b.push_back(m.profile.sf);b.push_back(m.profile.cr);b.push_back(m.profile.preamble);if(m.scan)b.push_back(1);else if(m.operating_khz){if(!m.operating_phy.fixed_modulation()||!m.operating_phy.valid()){b.push_back(3);put32(b,phy_code(m.operating_phy));}else{b.push_back(2);put32(b,m.operating_khz);}}return b;
}
inline bool decode_join(const Bytes &b,JoinMessage &m){
 if(b.empty()||b[0]<1||b[0]>4)return false;
 JoinMessage out;out.kind=JoinKind(b[0]);size_t p=1;
 if(!getstr(b,p,out.network,31)||!valid_network(out.network)||(b.size()-p!=25&&b.size()-p!=26&&b.size()-p!=30))return false;
 std::copy_n(b.begin()+p,6,out.target.begin());p+=6;out.epoch=get32(b.data()+p);p+=4;out.sequence=get32(b.data()+p);p+=4;
 out.profile.frequency=get32(b.data()+p);p+=4;out.profile.bandwidth=get32(b.data()+p);p+=4;
 out.profile.sf=b[p++];out.profile.cr=b[p++];out.profile.preamble=b[p++];
 if(p<b.size()){auto ext=b[p++];if(ext==1&&p==b.size())out.scan=true;else if(ext==2&&b.size()-p==4&&out.kind==JoinKind::Offer){out.operating_khz=get32(b.data()+p);if(!operating_channel(out.operating_khz))return false;}else if(ext==3&&b.size()-p==4&&out.kind==JoinKind::Offer){if(!decode_phy(get32(b.data()+p),out.operating_phy))return false;out.operating_khz=out.operating_phy.khz;}else return false;}
 if(out.operating_khz)out.operating_phy.khz=out.operating_khz;
 if(!out.profile.supported(out.scan))return false;
 if(out.kind==JoinKind::Request||out.kind==JoinKind::Restart){if(out.target!=Mac{}||out.epoch||out.sequence)return false;}
 else if(out.target==Mac{}||!out.epoch||!out.sequence)return false;
 m=std::move(out);return true;
}
inline bool refers_to(const JoinMessage &m,const Header &h){return m.target==h.mac&&m.epoch==h.boot&&m.sequence==h.seq;}
inline bool derive_join_key(const Key &root,const Bytes &context,Key &out){
 const auto *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
 return md&&mbedtls_md_hmac(md,root.data(),root.size(),context.data(),context.size(),out.data())==0;
}
// Discovery uses its own key domain; data and control keys are then bound to
// BOTH fresh challenges and complete MACs. A captured command from a prior
// association cannot authenticate even if the node has not rebooted.
inline bool discovery_key(const Key &root,const Mac &sender,bool down,Key &out){
 Bytes b{'L','A','P','-','j','o','i','n',uint8_t(down)};b.insert(b.end(),sender.begin(),sender.end());return derive_join_key(root,b,out);
}
struct Association {
 Header request{},offer{};Key data{},up{},down{};bool valid=false;
 bool derive(const Key &root,const Header &req,const Header &off,const std::string &network){
  valid=false;request=req;offer=off;
  Bytes b{'L','A','P','-','s','e','s','s','i','o','n',0};
  if(!putstr(b,network,31))return false;
  for(const Header *h:{&req,&off}){b.insert(b.end(),h->mac.begin(),h->mac.end());put32(b,h->boot);put32(b,h->seq);}
  b[11]=1;if(!derive_join_key(root,b,data))return false;
  b[11]=2;if(!derive_join_key(root,b,up))return false;
  b[11]=3;if(!derive_join_key(root,b,down))return false;
  valid=true;return true;
 }
 bool node_matches(const Header &h)const{return valid&&h.mac==request.mac&&h.boot==request.boot;}
 bool gateway_matches(const Header &h)const{return valid&&h.mac==offer.mac&&h.boot==offer.boot;}
};
}
