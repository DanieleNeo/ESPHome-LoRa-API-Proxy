#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
namespace esphome::lora_api_wire::ota {
// Transport framing only. The cipher is the upstream Noise implementation.
inline constexpr char UPLOAD_NOISE_PROLOGUE[]="LAP-OTA-UPLOAD-v1";
inline constexpr size_t UPLOAD_NOISE_PLAIN=512, UPLOAD_NOISE_TAG=16, UPLOAD_NOISE_HANDSHAKE=48;
class NoiseRecord {
 public:
 // One nonblocking read per invocation. 0 pending, 1 complete, -1 fatal.
 template<class Read> int read(Read io,size_t min,size_t max){
  if(used_<3){int n=io(bytes_.data()+used_,3-used_);if(n<0||size_t(n)>3-used_)return -1;used_+=size_t(n);if(used_<3)return 0;
   length_=(size_t(bytes_[1])<<8)|bytes_[2];if(bytes_[0]!=1||length_<min||length_>max||length_>bytes_.size()-3)return -1;return 0;}
  if(used_==length_+3)return 1;
  int n=io(bytes_.data()+used_,length_+3-used_);if(n<0||size_t(n)>length_+3-used_)return -1;used_+=size_t(n);return used_==length_+3?1:0;
 }
 bool prepare(size_t n){if(used_||!n||n>bytes_.size()-3)return false;length_=n;bytes_[0]=1;bytes_[1]=uint8_t(n>>8);bytes_[2]=uint8_t(n);return true;}
 template<class Write> int write(Write io){if(!length_)return -1;if(used_==length_+3)return 1;int n=io(bytes_.data()+used_,length_+3-used_);if(n<0||size_t(n)>length_+3-used_)return -1;used_+=size_t(n);return used_==length_+3?1:0;}
 uint8_t *data(){return bytes_.data()+3;}size_t size()const{return length_;}
 void reset(){volatile uint8_t *p=bytes_.data();for(size_t i=0;i<bytes_.size();++i)p[i]=0;used_=length_=0;}
 ~NoiseRecord(){reset();}
 private:std::array<uint8_t,3+UPLOAD_NOISE_PLAIN+UPLOAD_NOISE_TAG> bytes_{};size_t used_=0,length_=0;
};
}
