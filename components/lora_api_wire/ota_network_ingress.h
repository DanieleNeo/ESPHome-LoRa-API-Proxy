#pragma once
#include "ota_service.h"
namespace esphome::lora_api_wire::ota {
// Request body of a length-framed, mutually authenticated transport. This is
// NOT an authentication mechanism. A serialized authenticated endpoint must create a
// unique nonzero caller from its verified connection, recheck authorization
// and current target policy for every request, and close on malformed framing.
// Upload only: never expose prepare/start/activate or accept paths/slot/keys.
enum class UploadOp:uint8_t { Begin=1, Append=2, Finish=3, Abort=4 };
enum class UploadReply:uint8_t { Ok=0, Refused=1, Malformed=2 };
constexpr size_t NETWORK_UPLOAD_MAX=1+4+4096;
template<class Service> class NetworkUploadIngress {
 public:
 explicit NetworkUploadIngress(Service &service):service_(service){}
 UploadReply request(uint64_t connection,const uint8_t *p,size_t n,uint32_t now,const Policy &policy,bool authorized){
  service_.tick(now);
  if(!connection||!authorized||!policy.enabled){disconnect(connection);return UploadReply::Refused;}
  if(!p||!n||n>NETWORK_UPLOAD_MAX){disconnect(connection);return UploadReply::Malformed;}
  bool ok=false;
  switch(UploadOp(p[0])){
   case UploadOp::Begin:if(n!=5)return malformed(connection);ok=service_.begin_upload(connection,size_t(read_le(p+1,4)),now,true);break;
   case UploadOp::Append:if(n<6)return malformed(connection);ok=service_.append(connection,size_t(read_le(p+1,4)),p+5,n-5,now,true);break;
   case UploadOp::Finish:if(n!=1)return malformed(connection);ok=service_.finish_upload(connection,policy,now,true);break;
   case UploadOp::Abort:if(n!=1)return malformed(connection);disconnect(connection);return UploadReply::Ok;
   default:return malformed(connection);
  }
  return ok?UploadReply::Ok:UploadReply::Refused;
 }
 void tick(uint32_t now){service_.tick(now);}
 void disconnect(uint64_t connection){service_.disconnect(connection);}
 private:
 UploadReply malformed(uint64_t connection){disconnect(connection);return UploadReply::Malformed;}
 Service &service_;
};
}
