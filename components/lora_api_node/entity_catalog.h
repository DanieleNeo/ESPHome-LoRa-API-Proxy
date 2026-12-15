#pragma once
#include "esphome/components/lora_api_wire/control.h"
namespace esphome::lora_api_node {
// Match the existing virtual API FNV-1a key algorithm, including reserved keys.
inline uint32_t catalog_key(const std::string &id){
 uint32_t h=2166136261u;for(unsigned char c:id){h^=c;h*=16777619u;}return h;
}
inline const char *validate_catalog(const lora_api_wire::Snapshot &s){
 using namespace lora_api_wire;
 if(s.fields.empty()||s.fields.size()>(s.extended?MAX_ENTITIES:LEGACY_ENTITIES))return "entity count exceeds selected catalog capacity (16 legacy / 32 extended)";
 std::set<uint32_t> keys;
 for(const char *id:{"proxy_tx_power","proxy_tx_interval","proxy_request_snapshot","proxy_command_status","proxy_ping","proxy_survey_start","proxy_survey_cancel","proxy_survey_report","proxy_power_recommendation","proxy_power_trial","proxy_command_rtt","proxy_airtime_used","proxy_airtime_limit","proxy_airtime_wait","proxy_airtime_override","proxy_lab_enable","proxy_lab_disable","proxy_link_rssi","proxy_link_snr","proxy_down_rssi","proxy_down_snr"})keys.insert(catalog_key(id));
 for(const auto &f:s.fields){
  if(!valid_id(f.id)||f.id.compare(0,6,"proxy_")==0)return "invalid or reserved object ID";
  if(f.name.empty()||f.name.find('\0')!=std::string::npos||f.unit.find('\0')!=std::string::npos||f.cls.find('\0')!=std::string::npos)return "invalid metadata";
  const auto key=catalog_key(f.id);if(!key||!keys.insert(key).second)return "duplicate ID or virtual API key collision";
 }
 Snapshot worst=s;for(auto &f:worst.fields)if(f.kind==EntityKind::Text){f.text.assign(MAX_TEXT_BYTES,'x');f.text_valid=true;}
 Bytes encoded;if(s.friendly.find('\0')!=std::string::npos||!encode_modern(worst,encoded)||!schema_fingerprint(s))return "invalid identity/metadata or descriptor exceeds selected byte capacity (640 legacy / 1280 extended)";
 return nullptr;
}
}
