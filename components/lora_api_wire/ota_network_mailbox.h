#pragma once
#include "ota_network_session.h"
#include <mutex>
namespace esphome::lora_api_wire::ota {
// Single producer transport worker, single consumer gateway loop. No socket I/O,
// flash, gateway callback or cryptography while holding the mutex. One fixed
// inbound fragment and one outbound byte; no new caller before Dead is reaped.
// A transport loss may race a FINISH already dispatched by the owner; such a
// commit remains ambiguous to the client (not an activation).
class NetworkMailbox {
 public:
 enum class State {Idle,Offered,Active,Closing,Dead};
 static constexpr size_t CAP=512;
 struct Snapshot {State state;uint64_t caller;};
 Snapshot snapshot(){std::lock_guard<std::mutex> l(mu_);return {state_,caller_};}
 bool offer(uint64_t caller){std::lock_guard<std::mutex> l(mu_);if(!caller||state_!=State::Idle)return false;caller_=caller;state_=State::Offered;return true;}
 bool accept(uint64_t caller){std::lock_guard<std::mutex> l(mu_);if(!matches(caller,State::Offered))return false;state_=State::Active;return true;}
 void main_close(uint64_t caller,bool drain=true){std::lock_guard<std::mutex> l(mu_);if(matches(caller,State::Active)||matches(caller,State::Offered)){state_=State::Closing;used_=pos_=0;want_rx_=false;if(!drain)out_pending_=false;}}
 void worker_close(uint64_t caller){std::lock_guard<std::mutex> l(mu_);if(caller&&caller==caller_&&state_!=State::Idle){state_=State::Dead;used_=pos_=0;want_rx_=false;out_pending_=false;}}
 bool reap(uint64_t caller){std::lock_guard<std::mutex> l(mu_);if(!matches(caller,State::Dead))return false;caller_=0;state_=State::Idle;return true;}
 bool rx_space(uint64_t caller){std::lock_guard<std::mutex> l(mu_);return matches(caller,State::Active)&&used_==0&&want_rx_&&!out_pending_;}
 bool push_rx(uint64_t caller,const uint8_t *p,size_t n){std::lock_guard<std::mutex> l(mu_);if(!matches(caller,State::Active)||used_||!want_rx_||out_pending_||!p||!n||n>CAP)return false;std::copy_n(p,n,rx_.data());used_=n;pos_=0;want_rx_=false;return true;}
 int read(uint64_t caller,uint8_t *p,size_t n){std::lock_guard<std::mutex> l(mu_);if(!matches(caller,State::Active)||!p||!n)return -1;if(out_pending_)return 0;if(!used_){want_rx_=true;return 0;}size_t k=std::min(n,used_-pos_);std::copy_n(rx_.data()+pos_,k,p);pos_+=k;if(pos_==used_)pos_=used_=0;return int(k);}
 int write(uint64_t caller,const uint8_t *p,size_t n){std::lock_guard<std::mutex> l(mu_);if(!matches(caller,State::Active)||!p||n!=1)return -1;if(out_pending_)return 0;out_=*p;out_pending_=true;return 1;}
 bool peek_tx(uint64_t caller,uint8_t &v){std::lock_guard<std::mutex> l(mu_);if((!matches(caller,State::Active)&&!matches(caller,State::Closing))||!out_pending_)return false;v=out_;return true;}
 bool consume_tx(uint64_t caller){std::lock_guard<std::mutex> l(mu_);if((!matches(caller,State::Active)&&!matches(caller,State::Closing))||!out_pending_)return false;out_pending_=false;return true;}
 private:bool matches(uint64_t c,State s)const{return c&&caller_==c&&state_==s;}
 std::mutex mu_;State state_=State::Idle;uint64_t caller_=0;std::array<uint8_t,CAP> rx_{};size_t used_=0,pos_=0;uint8_t out_=0;bool out_pending_=false,want_rx_=false;
};
// Transport-neutral worker pump. IO callbacks must return 0 for would-block, negative
// for EOF/failure, actual byte count otherwise. Worker never calls owner.
// A pending transport write must be retried with same byte and address.
class NetworkMailboxPump {
 public:explicit NetworkMailboxPump(NetworkMailbox &m):m_(m){}
 ~NetworkMailboxPump(){close();}
 NetworkMailboxPump(const NetworkMailboxPump&)=delete;NetworkMailboxPump& operator=(const NetworkMailboxPump&)=delete;
 bool offer(uint64_t c,uint32_t now){if(caller_||!m_.offer(c))return false;caller_=c;start_=last_=now;return true;}
 void close(){if(caller_)m_.worker_close(caller_);caller_=0;}
 bool active()const{return caller_!=0;}
 template<class Read,class Write> bool poll(uint32_t now,bool authorized,Read read,Write write){
  if(!caller_)return false;
  if(!authorized||uint32_t(now-start_)>=600000||uint32_t(now-last_)>=30000){close();return false;}
  auto s=m_.snapshot();if(s.caller!=caller_||s.state==NetworkMailbox::State::Dead||s.state==NetworkMailbox::State::Idle){close();return false;}
  if(s.state==NetworkMailbox::State::Offered)return true;
  if(m_.peek_tx(caller_,out_)){int n=write(&out_,size_t(1));if(n<0||n>1){close();return false;}if(n){last_=now;if(!m_.consume_tx(caller_)){close();return false;}}return true;}
  if(s.state==NetworkMailbox::State::Closing){close();return false;}
  if(m_.rx_space(caller_)){int n=read(rx_.data(),rx_.size());if(n<0||size_t(n)>rx_.size()){close();return false;}if(n){last_=now;if(!m_.push_rx(caller_,rx_.data(),size_t(n))){close();return false;}}}return true;
 }
 private:NetworkMailbox &m_;uint64_t caller_=0;uint32_t start_=0,last_=0;std::array<uint8_t,NetworkMailbox::CAP> rx_{};uint8_t out_=0;
};
// Only the serialized owner thread calls this bridge. Resolve trusted policy
// and current authorization on EACH call, not from socket bytes. No concurrent
// access to gateway/service/storage. tick() of owner still runs separately.
template<class Owner> class NetworkMailboxOwner {
 public:NetworkMailboxOwner(NetworkMailbox &m,Owner &o):m_(m),owner_(o){}
 NetworkMailboxOwner(const NetworkMailboxOwner&)=delete;NetworkMailboxOwner& operator=(const NetworkMailboxOwner&)=delete;
 void poll(uint32_t now,const Policy &p,bool authorized){auto s=m_.snapshot();using S=NetworkMailbox::State;
  if(s.state==S::Dead){if(caller_){owner_.disconnect();caller_=0;}m_.reap(s.caller);return;}
  if(s.state==S::Offered){if(authorized&&p.enabled&&owner_.connect(s.caller,now,true)){caller_=s.caller;if(!m_.accept(caller_)){owner_.disconnect();caller_=0;}}else m_.main_close(s.caller);return;}
  if(s.state==S::Active&&caller_==s.caller){if(!authorized||!p.enabled){owner_.disconnect();m_.main_close(caller_,false);caller_=0;return;}if(!owner_.poll_network(now,p,authorized,[&](uint8_t *q,size_t n){return m_.read(caller_,q,n);},[&](const uint8_t *q,size_t n){return m_.write(caller_,q,n);})){owner_.disconnect();m_.main_close(caller_);caller_=0;}return;}
  if(s.state==S::Closing&&caller_){owner_.disconnect();caller_=0;}
 }
 private:NetworkMailbox &m_;Owner &owner_;uint64_t caller_=0;
};
}
