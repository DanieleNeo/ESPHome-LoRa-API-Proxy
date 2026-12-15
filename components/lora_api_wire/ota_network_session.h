#pragma once
#include "ota_network_ingress.h"
namespace esphome::lora_api_wire::ota {
// Single authenticated connection, owned by the serialized service thread.
// Transport callbacks must be nonblocking: return 0 for would-block, -1
// for EOF/error, or the actual positive byte count. Transport handshake and peer
// authentication are outside this class. Never call open from untrusted data.
// Exactly one I/O operation or one dispatch per poll; no read-ahead.
template<class Ingress> class NetworkUploadSession {
 public:
 static constexpr uint32_t IDLE_MS=30000, MAX_MS=600000;
 explicit NetworkUploadSession(Ingress &ingress):ingress_(ingress){}
 ~NetworkUploadSession(){close();}
 NetworkUploadSession(const NetworkUploadSession&)=delete;
 NetworkUploadSession& operator=(const NetworkUploadSession&)=delete;
 bool open(uint64_t caller,uint32_t now,bool authenticated){
  if(caller_||!caller||!authenticated)return false;
  caller_=caller;started_=last_=now;reset_frame();return true;
 }
 bool active()const{return caller_!=0;}
 void close(){if(caller_)ingress_.disconnect(caller_);caller_=0;reset_frame();}
 template<class Read,class Write> bool poll(uint32_t now,const Policy &policy,bool authorized,Read read,Write write){
  if(!caller_)return false;
  if(!authorized||!policy.enabled||uint32_t(now-last_)>=IDLE_MS||uint32_t(now-started_)>=MAX_MS){close();return false;}
  if(reply_pending_){
   const int n=write(&reply_,size_t(1));
   if(n<0||n>1){close();return false;}if(!n)return true;
   last_=now;if(reply_==uint8_t(UploadReply::Malformed)){close();return false;}reset_frame();return true;
  }
  if(header_used_<header_.size()){
   const auto remaining=header_.size()-header_used_;const int n=read(header_.data()+header_used_,remaining);
   if(n<0||size_t(n)>remaining){close();return false;}if(!n)return true;
   header_used_+=size_t(n);last_=now;
   if(header_used_==header_.size()){
    length_=(uint32_t(header_[0])<<24)|(uint32_t(header_[1])<<16)|(uint32_t(header_[2])<<8)|header_[3];
    if(!length_||length_>body_.size()){close();return false;}
   }return true;
  }
  if(used_<length_){
   const auto remaining=length_-used_;const int n=read(body_.data()+used_,remaining);
   if(n<0||size_t(n)>remaining){close();return false;}if(n){used_+=size_t(n);last_=now;}return true;
  }
  reply_=uint8_t(ingress_.request(caller_,body_.data(),length_,now,policy,authorized));reply_pending_=true;return true;
 }
 private:
 void reset_frame(){header_used_=used_=length_=0;reply_=0;reply_pending_=false;}
 Ingress &ingress_;uint64_t caller_=0;uint32_t started_=0,last_=0;
 std::array<uint8_t,4> header_{};std::array<uint8_t,NETWORK_UPLOAD_MAX> body_{};
 size_t header_used_=0,used_=0,length_=0;uint8_t reply_=0;bool reply_pending_=false;
};
}
