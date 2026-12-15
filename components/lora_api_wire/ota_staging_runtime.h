#pragma once
#include "ota_secure_frame.h"
#include "ota_ownership.h"
#include <memory>
#include <new>
namespace esphome::lora_api_wire::ota {
// RX dispatch building block. Packed staging is bound via an explicitly armed
// local runtime; the raw staging adapter remains a reference path.
// Local code must hold exclusive OTA ownership for the whole armed interval,
// pin an individually authenticated session and provide a trusted release
// floor. The referenced session is owned by the caller and must outlive us.
// The result is a prepared encrypted response; only the shared scheduler may
// transmit it. This class never reserves airtime or changes boot selection.
enum class StageRx { Ignored, Consumed, Response, Fault };
template<class Storage,class Crypto> class OtaStagingRuntime {
 public:
  OtaStagingRuntime(Storage &storage,Crypto &crypto,OtaOwnership &owner):storage_(storage),crypto_(crypto),owner_(owner){}
  OtaStagingRuntime(const OtaStagingRuntime&)=delete;
  OtaStagingRuntime& operator=(const OtaStagingRuntime&)=delete;
  bool arm(OtaSecureFrame &session,const Policy &policy){
    if(session_||!policy.enabled||!policy.installed_release||policy.board.empty()||policy.board.size()>=board_.size()||
       !session.node_session_for(policy.target))return false;
    auto lease=owner_.acquire(OtaOwnership::Kind::Raw);if(!lease||!storage_.open())return false;
    auto capacity=storage_.capacity();if(!capacity)return false;
    // Allocate the 4 KiB receive window only while locally armed; avoid a
    // large temporary on the ESPHome loop stack. Own the board string.
    endpoint_.reset(new(std::nothrow) OtaReceiveEndpoint());if(!endpoint_)return false;
    board_.fill(0);std::copy(policy.board.begin(),policy.board.end(),board_.begin());
    policy_=policy;policy_.board=std::string_view(board_.data(),policy.board.size());policy_.inactive_capacity=capacity;session_=&session;lease_=std::move(lease);return true;
  }
  void disarm(){session_=nullptr;endpoint_.reset();policy_={};lease_.reset();}
  StageRx receive(const Bytes &packet,Bytes &response){
    response.clear();if(!session_)return StageRx::Ignored;
    if(!storage_.capacity()){disarm();return StageRx::Fault;}
    OtaMessage m,reply;if(!session_->receive(packet,m))return StageRx::Ignored;
    if(!endpoint_->handle(m,policy_,crypto_,storage_,reply))return StageRx::Consumed;
    if(!session_->send(reply,response)){disarm();return StageRx::Fault;}
    return StageRx::Response;
  }
 private:
  Storage &storage_;Crypto &crypto_;OtaOwnership &owner_;OtaOwnership::Lease lease_;OtaSecureFrame *session_=nullptr;Policy policy_{};std::array<char,32> board_{};std::unique_ptr<OtaReceiveEndpoint> endpoint_;
};
}

#include "ota_orchestrator.h"
namespace esphome::lora_api_wire::ota {
// Packed counterpart to the raw staging adapter. Caller owns exclusive flash
// access, immutable running-image view, pinned individual session and release
// floor. Never arm both adapters concurrently. No boot selection or TX here.
template<class Storage,class Crypto,class Base,class Decoder> class PackedStagingRuntime {
 public:
  PackedStagingRuntime(Storage &storage,Crypto &crypto,Base &base,Decoder &decoder,OtaOwnership &owner):storage_(storage),crypto_(crypto),base_(base),decoder_(decoder),owner_(owner){}
  PackedStagingRuntime(const PackedStagingRuntime&)=delete;
  PackedStagingRuntime& operator=(const PackedStagingRuntime&)=delete;
  bool arm(OtaSecureFrame &session,const Policy &policy){
    if(session_||!policy.enabled||!policy.installed_release||policy.board.empty()||policy.board.size()>=board_.size()||
       !session.node_session_for(policy.target))return false;
    auto lease=owner_.acquire(OtaOwnership::Kind::Packed);if(!lease||!storage_.open())return false;
    auto capacity=storage_.capacity();if(!capacity)return false;
    endpoint_.reset(new(std::nothrow) PackedReceiveEndpoint());if(!endpoint_)return false;
    board_.fill(0);std::copy(policy.board.begin(),policy.board.end(),board_.begin());
    policy_=policy;policy_.board=std::string_view(board_.data(),policy.board.size());policy_.inactive_capacity=capacity;session_=&session;lease_=std::move(lease);return true;
  }
  void disarm(){session_=nullptr;endpoint_.reset();policy_={};lease_.reset();}
  StageRx receive(const Bytes &packet,Bytes &response){
    response.clear();if(!session_)return StageRx::Ignored;
    if(!storage_.capacity()){disarm();return StageRx::Fault;}
    OtaMessage m;if(!session_->receive(packet,m))return StageRx::Ignored;return receive_authenticated(*session_,m,response);
  }
  bool verified_manifest(std::array<uint8_t,MANIFEST_SIZE> &out)const{return endpoint_&&endpoint_->verified_manifest(out);}
  // Only called by the local authenticated RX route.
  StageRx receive_authenticated(OtaSecureFrame &session,const OtaMessage &m,Bytes &response){
    response.clear();if(session_!=&session)return StageRx::Ignored;
    if(!storage_.capacity()){disarm();return StageRx::Fault;}
    OtaMessage reply;if(!endpoint_->handle(m,policy_,crypto_,storage_,base_,decoder_,reply))return StageRx::Consumed;
    if(!session_->send(reply,response)){disarm();return StageRx::Fault;}
    return StageRx::Response;
  }
 private:
  Storage &storage_;Crypto &crypto_;Base &base_;Decoder &decoder_;OtaOwnership &owner_;OtaOwnership::Lease lease_;OtaSecureFrame *session_=nullptr;
  Policy policy_{};std::array<char,32> board_{};std::unique_ptr<PackedReceiveEndpoint> endpoint_;
};
}
