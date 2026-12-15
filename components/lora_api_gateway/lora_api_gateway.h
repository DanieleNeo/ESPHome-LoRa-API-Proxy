#pragma once
#include "esphome/core/component.h"
#include "esphome/components/noise/noise_handshake.h"
#include "esphome/components/lora_api_wire/crypto.h"
#include "proxy_protocol.h"
#include "esphome/components/lora_api_wire/control.h"
#include "esphome/components/lora_api_wire/radio_tx.h"
#include "esphome/components/lora_api_wire/runtime_airtime.h"
#include "esphome/components/lora_api_wire/ota_credentials.h"
#include "esphome/components/lora_api_wire/ota_boot_health.h"
#include "esphome/components/lora_api_wire/ota_installed.h"
#include "esphome/components/lora_api_wire/ota_activation.h"
#include "esphome/components/lora_api_wire/ota_local_job.h"
#include "esphome/core/hal.h"
#include "esphome/components/sx126x/sx126x.h"
#include "mdns_registry.h"
#include "link_survey.h"
#include "link_quality.h"
#include "rf_aggregation.h"
#include "channel_recommendation.h"
#include "power_recommendation.h"
#include "adaptive_network.h"
#include "esphome/components/lora_api_wire/discovery.h"
#include <array>
#include <deque>
#include <memory>
#include <vector>
#ifdef USE_LAP_OTA_GATEWAY
#include "esphome/components/lora_api_wire/ota_gateway_lifecycle.h"
namespace esphome::lora_api_wire::ota {template<class Gateway> class Esp32BankedGatewayOtaOwner;class Esp32NoiseUploadTask;}
#endif
namespace esphome::lora_api_gateway {
class Client;
class LoraApiGateway : public Component {
 public:
  LoraApiGateway();
  ~LoraApiGateway();
#ifdef USE_LAP_OTA_GATEWAY
  // Trusted local API, not exposed to the LAN or RF. Credentials are supplied
  // at runtime by the local operator, or by explicit opt-in embedded PSK.
  void configure_ota_deployment(const std::string &board,uint64_t floor,uint32_t capacity,const std::string &ip,uint16_t port,uint32_t latency_us,uint32_t heap,std::function<bool()> health);
  void set_ota_deployment_target_byte(unsigned i,uint8_t v){if(i<ota_target_.size())ota_target_[i]=v;}
  void set_ota_deployment_key_byte(unsigned i,uint8_t v){if(i<ota_signing_.size())ota_signing_[i]=v;}
  bool select_local_ota_target(const std::string &board,const lora_api_wire::ota::Target &target,const lora_api_wire::ota::PublicKey &key,uint64_t floor,uint32_t capacity);
  bool preerase_local_ota_sector();
  size_t local_ota_prepared_bytes()const;
  bool provision_local_ota_storage();
  bool retry_local_ota_attach();
  bool start_local_ota_upload(const std::array<uint8_t,32> &psk,uint32_t lease_ms);
  void set_ota_upload_key_byte(unsigned i,uint8_t v){if(i<ota_upload_key_.size())ota_upload_key_[i]=v;}
  bool start_configured_ota_upload(uint32_t lease_ms);
  void stop_local_ota_upload();
  bool local_ota_upload_listening() const;
  bool reset_local_ota_latency_guard();
  uint64_t local_ota_peak_us()const{return ota_latency_.peak_us();}
  bool local_ota_latency_tripped()const{return ota_latency_.tripped();}
  lora_api_wire::ota::Policy local_ota_policy()const;
  // Local callers must respect the same policy and serialized gateway loop.
  lora_api_wire::ota::Esp32BankedGatewayOtaOwner<LoraApiGateway>* local_ota_owner(){return ota_attached_&&!ota_shutdown_?ota_owner_.get():nullptr;}
  // Optional native HA controls; all calls remain on the ESPHome loop.
  enum class OtaAction : uint8_t { OpenUpload, CloseUpload, PrepareNormal, PrepareFast, EnterFast, Start, Pause, ReturnFast, Cancel, Activate, Reconcile, PrepareDeltaNormal, PrepareDeltaFast };
  bool set_ota_control_consent(std::function<bool()> consent);
  bool ota_control_select(const std::string &board,const lora_api_wire::ota::Target &target,const lora_api_wire::ota::PublicKey &key,uint64_t floor,uint32_t capacity);
  bool ota_control_action(OtaAction action,uint32_t upload_ms,uint32_t fast_ms);
  std::array<std::string,5> ota_control_status()const;
  void on_shutdown() override;
#endif
  void set_discovery(bool enabled,bool required,const std::string &network){discovery_enabled_=enabled;require_association_=required;network_=network;}
  void set_restart_announcements(bool enabled){restart_announcements_=enabled;}
  void set_scan_discovery(bool scan){scan_discovery_=scan;}
  bool radio_associated() const {for(unsigned i=0;i<MAX_NODES;++i)if(radio_associated(i))return true;return false;}
  void set_channel_mask(uint16_t m){channel_mask_=m;}
  void add_lab_channel(uint32_t f){channel_mask_.add_lab(f);}
  void set_scan_presets(uint8_t m){scan_presets_=m;}
  bool profile_allowed(const lora_api_wire::Phy &p)const{return p.valid(channel_mask_)&&(!scan_discovery_||lora_api_wire::scan_phy_allowed(p,channel_mask_,scan_presets_));}
  void set_radio(sx126x::SX126x *r){radio_=r;}
  void set_policy(int cap,uint32_t duty,unsigned profile=0){(void)cap;budget_.limit_ms=duty;regulatory_profile_=profile;budget_.set_eu(profile==0);if(profile!=2)budget_.allow_lab_override(false);if(profile!=0)budget_.set_fast_limit(0);}
  // Trusted local supervisor supplies an independently authorized identity.
  bool arm_boot_health(unsigned slot,const lora_api_wire::ota::Manifest &expected,std::function<bool()> ready);
  // Authorization survives re-association of this exact MAC, but not reset.
  bool request_boot_health(unsigned slot,const lora_api_wire::ota::Manifest &expected,std::function<bool()> ready);
  bool request_remote_activation(unsigned slot,const lora_api_wire::ota::Manifest &expected,const lora_api_wire::ota::BootHealthIdentity &signed_identity,uint64_t nonce,std::function<bool()> ready);
  void end_boot_health(){activation_session_.reset();boot_health_authorized_=false;boot_health_ready_={};if(boot_health_armed_)disarm_ota_rx();}
  // Explicit local installed-identity query after boot health has ended.
  bool request_installed(unsigned slot,const lora_api_wire::ota::Manifest &target,const lora_api_wire::ota::BootHealthIdentity &expected,uint64_t nonce);
  bool consume_installed(const lora_api_wire::ota::BootHealthIdentity &expected);
  bool installed_query_active()const{return installed_client_.active();}
  void end_installed(){if(installed_client_.active())disarm_ota_rx();}
  // Local authorized owner only. Bundle was opened under trusted signature policy.
  template<class Crypto> bool begin_packed_ota(unsigned slot,std::shared_ptr<const lora_api_wire::ota::FirmwareBundle> bundle,Crypto &crypto,uint32_t base_size,const lora_api_wire::ota::Digest &base_hash,lora_api_wire::ota::AirtimeMode mode){
    using namespace lora_api_wire::ota;
    if(boot_health_authorized_||packed_job_.running()||!bundle||slot>=MAX_NODES||!radio_associated(slot)||bundle->target().target!=peers_[slot].association.request.mac||
       (mode==AirtimeMode::Fast&&!budget_.fast_allowed(channel_mask_)))return false;
    auto session=arm_ota_rx(slot,[this](auto &secure,const auto &m){packed_job_.receive(secure,m,millis(),ota_tx_.state());});
    if(!session)return false;
    if(!packed_job_.begin(std::move(session),std::move(bundle),crypto,base_size,base_hash)){disarm_ota_rx();return false;}
    packed_mode_=mode;packed_owned_=true;return true;
  }
  void end_packed_ota(){if(packed_owned_)disarm_ota_rx();}
  lora_api_wire::ota::LocalJobState packed_ota_state()const{return packed_job_.state();}
  uint32_t packed_ota_committed()const{return packed_job_.committed();}
  void set_ota_mac_byte(unsigned slot,unsigned index,uint8_t value){ota_credentials_.set_mac_byte(slot,index,value);}
  void set_ota_key_byte(unsigned slot,unsigned index,uint8_t value){ota_credentials_.set_key_byte(slot,index,value);}
  bool set_fast_airtime_limit(uint32_t cap){return budget_.set_fast_limit(regulatory_profile_==0?cap:0)&&(!cap||regulatory_profile_==0);}
  void set_lab_override_allowed(bool allowed){budget_.allow_lab_override(allowed&&regulatory_profile_==2);}
  bool set_airtime_override(bool enabled);
  void set_adaptive_network(bool enabled){adaptive_enabled_=enabled;}
  bool start_adaptive_trial(bool frequency);
  const std::string &adaptive_status()const{return adaptive_status_;}
  // Local FAST owner uses the existing unanimous, durable network migration.
  bool fast_profile_eligible(const lora_api_wire::Phy &p)const{return budget_.ready()&&profile_allowed(p)&&budget_.fast_profile_allowed(p,channel_mask_);}
  // Reserved for a single trusted serialized OTA deployment owner. Callback
  // must be bounded and must outlive the gateway; never call from a worker.
  bool set_local_ota_tick(std::function<void(uint32_t)> tick){if(local_ota_tick_||!tick)return false;local_ota_tick_=std::move(tick);return true;}
  bool ota_migration_ready()const;
  bool ota_migration_verified()const{return migration_status_=="Operating channel verified by all members";}
  bool request_channel(uint32_t khz);
  bool request_profile(const lora_api_wire::Phy &p);
  lora_api_wire::Phy active_phy()const{return active_phy_;}
  std::string airtime_status(uint32_t now);
  bool scan_mode()const{return scan_discovery_;}
  bool forget_node(unsigned slot);
  std::string member_identity(unsigned slot)const;
  std::string membership_summary()const;
  uint32_t active_channel() const{return active_channel_;}
  uint32_t preferred_channel() const{return preferred_channel_;}
  const std::string &migration_status()const{return migration_status_;}
  bool migrating()const{return requested_channel_!=0;}
  bool survey_acquire();
  bool survey_restore();
  bool survey_should_yield() const;
  void survey_finish(){survey_owned_=false;}
  bool survey_owned()const{return survey_owned_;}
  sx126x::SX126x *survey_radio()const{return radio_;}
  bool can_apply_local_power()const{return !survey_owned_&&!migrating()&&!discovery_window_&&!power_trial_busy()&&radio_idle();}
  void queue_command(const protocol::Message &m,unsigned slot=0);
  bool start_link_survey(unsigned slot);
  void cancel_link_survey(unsigned slot);
  void observe_local_power(int p){if(p!=gateway_power_){gateway_power_=p;for(auto &peer:peers_)peer.survey.power_consistent=false;}}
  bool start_power_trial(unsigned slot);
  RfAggregation::Result rf_measurements(uint32_t now,uint16_t sources=0x1ffu) const {return rf_aggregation_.calculate(now,sources&(rf_registered_mask()|0x100u));}
  bool record_local_rf(const RfAggregation::Bins &bins,uint32_t now){return rf_aggregation_.add(RfAggregation::LOCAL,bins,now);}
  const std::string &rf_report()const{return rf_report_;}
  LinkQuality link_quality(unsigned slot,uint32_t now) const {return slot<MAX_NODES?LinkQuality::evaluate(peers_[slot].survey,now,active_phy_,radio_associated(slot)):LinkQuality{};}
  const LinkSurvey *link_survey(unsigned slot)const{return slot<MAX_NODES?&peers_[slot].survey:nullptr;}
  void set_key_byte(unsigned i,uint8_t v){if(i<key_.size())key_[i]=v;}
  void set_radio_key_byte(unsigned i,uint8_t v){if(i<radio_key_.size())radio_key_[i]=v;}
  void set_mdns_discovery(bool enabled){mdns_discovery_=enabled;}
  void set_base_port(uint16_t port){base_port_=port;}
  // Legacy aliases for older YAML configurations.
  bool tracker_online() const{return nodes_[0].online;}
  unsigned registered_nodes() const {unsigned n=0;for(const auto &p:peers_)if(p.replay.bound())++n;return n;}
  unsigned online_nodes() const {unsigned n=0;for(const auto &node:nodes_)if(node.online)++n;return n;}
  float rssi() const{return peers_[0].rssi;}float snr() const{return peers_[0].snr;}
  unsigned client_count() const{return clients_.size();}
  bool mdns_published() const{for(const auto &r:mdns_registries_)if(r.published())return true;return false;}
  void receive_packet(const std::vector<uint8_t>&packet,float rssi,float snr);
  // ByteView in newer ESPHome is borrowed; copy before entering the common decoder.
  template<class Packet> void receive_packet(const Packet &packet,float rssi,float snr){receive_packet(std::vector<uint8_t>(packet.begin(),packet.end()),rssi,snr);}
  void setup() override;void loop() override;void dump_config() override;
  float get_setup_priority() const override{return setup_priority::AFTER_WIFI;}
 protected:
  bool survey_owned_=false;
  enum class TxKind { None, Response, Command, JoinOffer, Restart, Ota };
  TxKind tx_kind_=TxKind::None;
  bool rx_guard_active_=false;
  uint32_t rx_guard_until_=0,tx_started_=0,tx_seq_=0, trial_tx_started_=0;
  void finish_tx();
  bool stage_ota_tx(unsigned slot,const lora_api_wire::Bytes &packet,lora_api_wire::ota::AirtimeMode mode,uint32_t now);
  // Trusted local owner; no public/native API arming. One consumer at a time.
  lora_api_wire::ota::LocalOtaRxRoute::SessionHandle arm_ota_rx(unsigned slot,lora_api_wire::ota::LocalOtaRxRoute::Handler handler);
  void disarm_ota_rx();
  bool validate_ota_rx();
  std::array<lora_api_wire::ota::LocalOtaRxRoute,8> ota_rx_{};int ota_rx_slot_=-1;
  lora_api_wire::ota::InstalledClient installed_client_;
  bool boot_health_armed_=false;uint32_t boot_health_start_=0;
  bool boot_health_authorized_=false;uint32_t boot_health_authorized_at_=0;
  lora_api_wire::ota::Manifest boot_health_expected_{};std::function<bool()> boot_health_ready_;
  void pump_boot_health_authorization(uint32_t now);
  lora_api_wire::ota::LocalOtaRxRoute::SessionHandle health_session_,activation_session_;
  lora_api_wire::ota::BootHealthIdentity activation_identity_{};uint64_t activation_nonce_=0;uint32_t activation_at_=0,activation_next_=0;
  void pump_remote_activation(uint32_t now);
  std::function<void(uint32_t)> local_ota_tick_;
#ifdef USE_LAP_OTA_GATEWAY
  std::function<bool()> ota_control_consent_;
  bool ota_control_active_=false,ota_control_reconcile_=false;
  bool ota_control_allowed()const;void ota_control_tick(uint32_t now);
  void setup_ota_deployment();bool attach_ota_deployment();bool ota_upload_health()const;
  std::string ota_board_,ota_bind_;uint64_t ota_floor_=0;uint32_t ota_capacity_=0,ota_heap_=0;uint16_t ota_port_=0;
  lora_api_wire::ota::Target ota_target_{};lora_api_wire::ota::PublicKey ota_signing_{};
  std::array<uint8_t,32> ota_upload_key_{};
  std::function<bool()> ota_health_;bool ota_attached_=false,ota_shutdown_=false;
  int64_t ota_poll_start_=0;lora_api_wire::ota::UploadLatencyGuard ota_latency_;
  std::unique_ptr<lora_api_wire::ota::Esp32BankedGatewayOtaOwner<LoraApiGateway>> ota_owner_;
  std::unique_ptr<lora_api_wire::ota::Esp32NoiseUploadTask> ota_network_;
#endif
  lora_api_wire::ota::LocalPackedJob packed_job_;bool packed_owned_=false;
  lora_api_wire::ota::AirtimeMode packed_mode_=lora_api_wire::ota::AirtimeMode::Normal;
  void pump_ota_tx(uint32_t now);
  unsigned ota_slot_=0;
  bool pump_channel(uint32_t now);
  enum class MigrationPhase {Idle,Prepare,Commit,Verify,Finalize,Recover};
  MigrationPhase group_phase_=MigrationPhase::Idle;
  uint16_t group_members_=0,group_done_=0;
  int32_t group_token_=0;uint32_t group_id_=0,group_retune_due_=0,group_commit_started_=0;
  int group_wait_slot_=-1;bool group_failed_=false,group_durable_=false;
  bool adaptive_enabled_=false;
  AdaptiveNetworkTrial adaptive_trial_;
  std::string adaptive_status_="Idle";
  bool pump_group(uint32_t now);
  void group_receipt(lora_api_wire::Operation op,bool accepted,float rssi,float snr,const lora_api_wire::Receipt &r);
  void group_phase(MigrationPhase phase,uint32_t now);
  void group_end(bool success);
  void restore_channel_preference();
  bool save_channel_preference(uint32_t khz);
  bool tune(const lora_api_wire::Phy &p);
  lora_api_wire::Phy active_phy_{}, previous_phy_{}, requested_phy_{}, preferred_phy_{};
  bool profile_transaction_=false;
  lora_api_wire::ChannelPlan channel_mask_=lora_api_wire::ALL_CHANNELS;
  uint8_t scan_presets_=lora_api_wire::ALL_SCAN_PRESETS;
  uint32_t active_channel_=lora_api_wire::BOOTSTRAP_KHZ,requested_channel_=0,channel_deadline_=0;
  bool channel_trial_=false;
  std::string migration_status_="Bootstrap active";
  uint32_t preferred_channel_=lora_api_wire::BOOTSTRAP_KHZ, next_window_=0, window_end_=0;
  bool discovery_window_=false, scan_discovery_=false;
  uint32_t previous_channel_=lora_api_wire::BOOTSTRAP_KHZ;
  void receive_join(const lora_api_wire::Bytes &packet,uint32_t now);
  void pump_join(uint32_t now);
  void arm_restart_announcements();
  void pump_restart_announcement(uint32_t now);
  bool restart_announcements_=true;
  lora_api_wire::Bytes restart_packet_;
  unsigned restart_remaining_=0;
  uint32_t restart_started_=0,restart_due_=0;
  bool discovery_enabled_=true,require_association_=false;
  std::string network_="home";
  void close_node(unsigned node);
  void prepare_response(const lora_api_wire::Header &h,uint32_t now);
  void receive_receipt(const lora_api_wire::Bytes &packet,uint32_t now,float rssi,float snr);
  void publish_link_survey(unsigned slot);
  void stop_link_survey(unsigned slot,LinkSurvey::Status reason,uint32_t now);
  void pump_response(uint32_t now);
  void pump_command(uint32_t now,bool stop_only=false);
  void clear_commands();
  struct PendingCommand {lora_api_wire::Operation op;int32_t value;uint32_t at;uint32_t schema=0;float argument=0;lora_api_wire::LightCommand light{};lora_api_wire::ClimateCommand climate{};};
  // Stable slots are persisted by the replay store, including offline membership.
  static constexpr unsigned MAX_NODES=8;
  struct Peer {
    lora_api_wire::SnapshotWatermark replay;
    lora_api_wire::Association association,candidate;
    lora_api_wire::Bytes offer_packet;
    uint32_t offer_due=0,offer_created=0;
    bool offer_pending=false;
    std::deque<PendingCommand> commands;
    lora_api_wire::Header command_header{},snapshot_header{},response_header{};
    lora_api_wire::Bytes command_packet,response_packet;
    uint32_t command_due=0,command_started=0,receipt_state_seq=0;
    unsigned command_attempts=0;
    lora_api_wire::Operation active_command=lora_api_wire::Operation::None;
    LinkSurvey survey;
    bool survey_probe=false;
    bool power_trial_requested=false;uint32_t power_trial_at=0,power_trial_seen=0;
    lora_api_wire::Snapshot descriptor;
    lora_api_wire::Operation queued=lora_api_wire::Operation::None,inflight=lora_api_wire::Operation::None;
    int32_t queued_value=0;
    uint32_t response_due=0,queued_at=0;
    unsigned attempts=0;
    bool response_pending=false,response_confirmed=false;
    lora_api_wire::Assembly assembly;
    float rssi=NAN,snr=NAN;
  };
  std::array<Peer,MAX_NODES> peers_{};
  int gateway_power_=LinkSurvey::UNKNOWN_POWER;
  bool power_trial_busy() const;
  PowerRecommendation power_recommendation(unsigned slot,uint32_t now) const;
  RfAggregation rf_aggregation_;
  std::string rf_report_;
  RfAggregation::Result rf_cached_;
  uint16_t rf_registered_mask()const;
  uint16_t rf_online_mask()const;
  void update_rf_report(uint32_t now);
  uint32_t rf_last_update_=0;
  uint16_t rf_last_registered_=0,rf_last_online_=0;
  unsigned selected_=0,tx_peer_=0,next_peer_=0;
  Peer &peer(){return peers_[selected_];}
  const Peer &peer()const{return peers_[selected_];}
  int find_peer(const lora_api_wire::Mac &mac) const;
  int free_peer(uint32_t now) const;
  unsigned sole_slot()const;
  bool restore_peers();
  virtual bool ensure_listener(unsigned slot);
  bool radio_idle()const;
  bool can_schedule_command()const;
  bool radio_associated(unsigned slot)const;
  sx126x::SX126x *radio_=nullptr;
  lora_api_wire::Mac gateway_mac_{};
  lora_api_wire::Key down_key_{};
  lora_api_wire::ota::RuntimeAirtime budget_;
  lora_api_wire::ota::OtaCredentialCatalog ota_credentials_;
  lora_api_wire::ota::OtaTxSlot ota_tx_;
  lora_api_wire::RadioTx tx_;
  uint32_t gateway_epoch_=0,control_seq_=0;
  bool control_ready_=false;unsigned regulatory_profile_=0;

  void update_mdns(uint32_t now);
  std::array<MdnsRegistry,MAX_NODES> mdns_registries_{};
  uint32_t mdns_last_check_=0;
  bool mdns_discovery_=true;
  std::array<protocol::Node,MAX_NODES> nodes_{};
  std::array<int,MAX_NODES> listeners_;
  std::array<uint8_t,32> key_{};lora_api_wire::Key radio_key_{};
  noise::NoiseContext context_;
  std::vector<std::unique_ptr<Client>> clients_;
  uint16_t base_port_=6054;
};
}
