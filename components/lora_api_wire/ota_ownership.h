#pragma once
#include <atomic>
#include <utility>
namespace esphome::lora_api_wire::ota {
// One arbiter per device. All flash writers must participate; this is NOT an
// ESP-IDF global flash lock. Arbiter must outlive leases. Never force release.
class OtaOwnership {
 public:
 enum class Kind:unsigned { None, Raw, Packed, OtherOta, Boot };
 class Lease {
  public:
   Lease()=default;Lease(const Lease&)=delete;Lease& operator=(const Lease&)=delete;
   Lease(Lease&& o)noexcept:owner_(std::exchange(o.owner_,nullptr)){}
   Lease& operator=(Lease&& o)noexcept{if(this!=&o){reset();owner_=std::exchange(o.owner_,nullptr);}return *this;}
   ~Lease(){reset();}explicit operator bool()const{return owner_!=nullptr;}
   void reset(){if(owner_){owner_->kind_.store(Kind::None);owner_=nullptr;}}
  private:friend class OtaOwnership;explicit Lease(OtaOwnership *o):owner_(o){} OtaOwnership *owner_=nullptr;
 };
 Lease acquire(Kind kind){if(kind==Kind::None)return {};Kind empty=Kind::None;if(!kind_.compare_exchange_strong(empty,kind))return {};return Lease(this);}
 Kind current()const{return kind_.load();}
 private:std::atomic<Kind> kind_{Kind::None};
};
}
