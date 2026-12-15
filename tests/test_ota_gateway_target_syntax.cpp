// Host syntax only: instantiate the target composition with actual gateway
// declarations and a POSIX reference adapter. Not a real target filesystem.
#include "../components/lora_api_gateway/lora_api_gateway.h"
#include "../components/lora_api_wire/ota_gateway_esp32.h"
#include "../components/lora_api_wire/ota_upload_posix.h"
using namespace esphome::lora_api_wire::ota;
void syntax_only(esphome::lora_api_gateway::LoraApiGateway &gateway,PosixBundleUpload &upload){
 auto open=[](const Policy &p,MbedTlsCrypto &c){return FirmwareBundle::open(FilePackageSource::open("/not-a-real-target/path",1024),p,c);};
 Esp32GatewayOtaOwner owner(gateway,upload,open);
 owner.attach();owner.owner.tick(0);
}
#include "../components/lora_api_wire/ota_gateway_banked_esp32.h"
void banked_syntax_only(esphome::lora_api_gateway::LoraApiGateway &gateway){
 Esp32BankedGatewayOtaOwner owner(gateway);owner.locate();owner.provision_empty(false);
 owner.attach([](){return Policy{};},[](){return false;});owner.recover_storage(false);
}
