# ESPHome LoRa API Proxy — 0.8.0-alpha17 (qualification candidate)

**Current candidate: 0.8.0-alpha17.** Both FIX4 ESPHome 2026.11.3 / ESP-IDF 5.5.6 target builds and real native Python/Noise-C interoperability passed. Legacy OTA TLS adapters and certificate tooling are removed. A clean target rebuild of this candidate and hardware qualification remain required; do not flash the build-only fixtures. See [final qualification](docs/ota-qualification-080-alpha17.md).

The development notes below describe their respective historical increments, not current prerequisites.


**Qualification correction (dev10-fix4):** FIX3 gateway compiled successfully; radio-only node link requires explicit ECDSA/ECP support. Both OTA codegen paths now declare `require_mbedtls_ecp()` without TLS. Compile-only runner supports `--target node` or `--target gateway`. Actual FIX4 target rebuild still required.

**Qualification correction (dev10-fix3):** isolate legacy TLS target adapters from ESPHome aggregate headers, and compile the Noise server/worker only for the opt-in gateway (native interoperability harness preserved). FIX2 integer portability correction included in the full snapshot. Actual target rebuild still required.

**Qualification correction (dev10-fix1):** ordinary `proxy.yaml` / `proxy.local.yaml` use the same component list again; the build-only OTA gateway fixture explicitly imports `lora_ota_controls`. Runtime version remains dev10. See [qualification follow-up](docs/ota-qualification-dev10-fix1.md).

**Current development increment: 0.8.0-alpha17-dev10 (candidate).** Optional OTA panel in the existing spectrum card or standalone Lovelace card, using the native gateway controls from dev9. Explicit confirmation of activation/cancel, authoritative job/FAST diagnostics, real Chromium regressions with simulated HA, and host gateway syntax. Actual ESP32, Noise interoperability and physical qualification remain blocked. See [OTA dashboard](docs/ota-dashboard-080-alpha17-dev10.md).


**Previous increment: 0.8.0-alpha17-dev8 (candidate).** Optional embedded dedicated upload PSK with explicit local listener grant, app-controlled rollback compile gate and isolated compile-only target fixtures. Real Noise/ESPHome target build and hardware qualification remain blocked; no deployment. See [operational workflow](docs/ota-workflow-080-alpha17-dev8.md).

**Previous increment: 0.8.0-alpha17-dev7 (candidate).** Hardened host record replies/deadlines, independent upload key generation, and real Noise-C/Python gateway interoperability harness. Host controls and selected regressions pass; actual Noise libraries are unavailable here, so cryptographic interop, target build and deployment remain blocked. Historical TLS fixtures are retained (not a fallback). See [Noise qualification](docs/ota-noise-qualification-080-alpha17-dev7.md).

**Previous increment: 0.8.0-alpha17-dev6 (candidate).** Dedicated Noise PSK upload replaces active TLS path; historical TLS fixtures retained but not a fallback. One-command signed bundle preparation/optional upload. Host framing/lifecycle and regression qualification only; real Noise interoperability and target compilation blocked. Distribution suspended. See [Noise transport](docs/ota-noise-080-alpha17-dev6.md).

**Previous increment: 0.8.0-alpha17-dev5.** Optional protected credential input and offline target partition preflight. Host qualification only; full provisioning, transport decision, real ESP32 build and physical qualification remain open. See [target readiness](docs/ota-target-readiness-080-alpha17-dev5.md).

**Previous increment: 0.8.0-alpha17-dev3.** Optional gateway lifecycle/owner, candidate FreeRTOS TLS task, bounded lease, explicit runtime credentials and local certificate generator, owner poll latency guard. Host tests and declaration-stub syntax only; no actual ESPHome/ESP-IDF build, credential transport, flash isolation or physical qualification. Production deployment remains suspended. See [gateway lifecycle](docs/ota-gateway-lifecycle-080-alpha17-dev3.md).

**Previous increment: 0.8.0-alpha17-dev2.** A/B persistent bundle storage, bounded TLS worker mailbox and experimental ESP32 Mbed TLS 3.6 server/explicit banked gateway composition. See [target TLS and storage](docs/ota-target-storage-080-alpha17-dev2.md).

**Previous increment: 0.8.0-alpha17-dev1.** Node owner and host-qualified gateway composition. See [deployment integration](docs/ota-deployment-080-alpha17-dev1.md).

**Previous increment: 0.8.0-alpha15.** Fixed-parameter raw LZMA1 decoder (no external decoder library) and explicit ESP32 device owner composition, qualified on host and target API stubs. Real ESPHome toolchain, automatic startup/writer exclusivity and physical validation remain release gates. See [target integration](docs/ota-target-080-alpha15.md).

**Previous increment: 0.8.0-alpha14.** Local autonomous device owner, verified signed manifest receipt before VERIFIED, same-route remote activation, explicit recovery and automatic installed reporting. Host increment only; actual ESPHome startup and exclusive target integration remain open. See [device OTA manager](docs/ota-device-manager-080-alpha14.md).

**Previous increment: 0.8.0-alpha13.** Individually authenticated remote activation of a STAGED signed manifest, explicit bounded local node permit, serialized callback outside RX and one-shot simulated restart/rejoin/confirmation. Host qualified only; no automatic ESPHome owner, network ingress, target SDK or physical bootloader qualification. See [remote activation](docs/ota-activation-080-alpha13.md).

**Previous increment: 0.8.0-alpha12.** Serialized local OTA service, authenticated installed-manifest query and durable CONFIRMED reconciliation through both radio loops. Host qualified; no LAN endpoint, automatic remote activation, target boot owner or hardware qualification. See [OTA service](docs/ota-service-080-alpha12.md).

**Previous increment: 0.8.0-alpha11.** Local device boot lifecycle, explicit activation/restart callback, exact STAGED manifest health authorization, bounded re-association across the gateway radio loop. Host qualified in tested scope; no automatic ESPHome boot owner, physical restart or network uploader. See [device lifecycle](docs/ota-device-080-alpha11.md).

**Previous increment: 0.8.0-alpha10.** Persistent local OTA supervisor and bounded POSIX bundle upload core, NVS journal adapter, explicit reauthorization before resume. Host qualified; no actual ESPHome network uploader, automatic activation or target build. See [supervisor and upload core](docs/ota-supervisor-080-alpha10.md).

**Previous increment: 0.8.0-alpha9.** Locally authorized file-backed packed sender/staging owner wired into both radio loops; shared airtime scheduler, same-association query correlation and authenticated boot-health exchange. Host qualified; no public upload, target boot supervisor, automatic activation or compact LZMA SDK target build. See [local runtime integration](docs/ota-local-runtime-080-alpha9.md).

**Previous increment: 0.8.0-alpha8.** Local boot validation and persistent release/identity journal; signed staged image rehash, application-controlled confirmation gate, health proof contract, rollback deadline and crash reconciliation. Host and ESP-IDF stub qualification only. No live boot manager, authenticated health exchange wiring or public activation. See [boot validation](docs/ota-boot-080-alpha8.md).

**Previous increment: 0.8.0-alpha7d.** File-backed signed bundle admission, random-access full/delta selection and pinned sender lifetime; read-only running partition identity from trusted image length; cooperative exclusive staging ownership. Host qualification only. No public upload, ESPHome filesystem mount, global OTA lock or boot activation. See [firmware management](docs/ota-firmware-management-080-alpha7d.md).

**Previous increment: 0.8.0-alpha7c.** Independent qualified EU868 subband airtime with atomic migration from aggregate debt; authenticated, locally armed RX dispatch in gateway/node loops; packed sender/staging adapters accept authenticated messages. Host qualification only. No public OTA manager, exclusive flash ownership or activation. See [operational OTA integration](docs/ota-operational-080-alpha7c.md).

**Previous increment: 0.8.0-alpha7b.** Host-qualified opt-in high-band FAST in the shared runtime TX scheduler, preserving all aggregate airtime debt; successful TX completion is distinct from admission. Static individual OTA credentials and association-bound key derivation; no automatic retune or live RX/activation. Independent band accounting, SDK target build and exclusive update ownership remain open. See [runtime FAST and credentials](docs/ota-runtime-080-alpha7b.md).

**Previous increment: 0.8.0-alpha7.** Host-qualified authenticated packed OTA orchestration, exact base selection, selective record fragmentation, gateway TX-completion adapter and armed staging RX adapter. FAST is reference-budget only; live RX/sender, exclusive flash ownership, individual credentials and target SDK remain open. See [packed OTA orchestration](docs/ota-orchestration-080-alpha7.md).

**Previous increment: 0.8.0-alpha6.** Independent sector differential updates, immutable base identity, raw LZMA1 reference backend and full-image fallback. Signed target verification and existing checkpoint preserved. Optional compact SDK adapter not yet built; no live compressed/delta framing or activation. See [delta updates](docs/ota-delta-080-alpha6.md).

**Previous increment: 0.8.0-alpha5.** Independent 4 KiB sector compression, offline LZ4-HC package generator, bounded C++ decoder and signed receiver sector ingress. Raw fallback, durable decoded offset, final original SHA-256. Host-only; no compressed radio protocol or live OTA activation. See [firmware compression](docs/ota-compression-080-alpha5.md).

**Previous increment: 0.8.0-alpha4b.** Common persistent runtime airtime counter and internal bounded OTA TX scheduler slot. Normal and explicit laboratory OTA admission share all ordinary debt; FAST remains disabled in the live scheduler. No public OTA arming or live RX dispatch. See [runtime integration](docs/ota-runtime-080-alpha4b.md).

**Previous increment: 0.8.0-alpha4.** Inactive ESP32 partition staging adapter and authenticated RX staging dispatcher, qualified against host ESP-IDF/NVS stubs. Live OTA, target compilation, per-node credentials, unified live airtime, exclusive OTA ownership, durable release floor and activation remain open. See [flash staging](docs/ota-flash-080-alpha4.md).

**Previous increment: 0.8.0-alpha3.** Host-qualified authenticated OTA reference protocol, selective acknowledgments, resumable sender/receiver and candidate durable subband budget manager. Live OTA is still disabled: the production scheduler, individual RF roots, target storage, persistent anti-rollback and boot integration remain gates. See [OTA transport](docs/ota-transport-080-alpha3.md).

**Previous development candidate: 0.7.0-RC1.** Network consolidation: shared manual/adaptive migration lease guard, expired-trial RX rejection and diagnostic exclusion during migration. See [network consolidation](docs/network-consolidation-070-rc1.md) and [OTA feasibility](docs/ota-feasibility-080.md). Target and physical qualification remain mandatory; no autonomous initiation, no OTA implementation.

**Previous increment: 0.7.0-alpha8.** Opt-in, explicitly started coordinated channel/SF trials with two fresh first-attempt VERIFY rounds per member, fixed-power and margin checks, and existing durable commit/recovery. No autonomous initiation. See [coordinated network](docs/coordinated-network-070-alpha8.md). Target and RF qualification pending.

**Previous increment: 0.7.0-alpha7.** Bounded independent telemetry and snapshot retry spacing; transmission-driven peer rotation and priority for queued STOP and ordinary commands over link survey probes. No automatic RF changes. See [traffic scheduling](docs/multi-node-traffic-070-alpha7.md). Target and RF qualification pending.

**Previous increment: 0.7.0-alpha5.** Diagnostic-only channel and single-step SF trial recommendations based on complete fresh evidence and local profile policy. No autonomous RF changes. See [channel recommendation](docs/channel-recommendation-070-alpha5.md). Target and RF qualification pending.

**Previous increment: 0.7.0-alpha4.** Per-peer descriptive link quality evidence: round-trip confirmation fractions and Wilson lower bounds, minimum directional SNR margin and asymmetry, freshness and PHY/session checks. No autonomous RF changes. See [link quality](docs/link-quality-070-alpha4.md). Target and RF qualification pending.

**Previous increment: 0.7.0-alpha3.** Bounded distributed passive RF aggregation, equal source weighting, observation expiry and native diagnostic network report. Optional compatible local gateway monitor input; no automatic RF changes. See [RF aggregation](docs/rf-aggregation-070-alpha3.md). Target and RF qualification pending.

**Previous increment: 0.7.0-alpha2.** Adds an opt-in authenticated remote passive sweep on legacy synchronous SX126x nodes (ten fixed frequency centres, shared GFSK RSSI statistics, restore before report). The native async backend retains ordinary transport and link survey; remote passive scanning is not advertised. Include `lora_survey_core` in the node external component list. No NVS changes. Target/RF qualification pending. See [remote passive survey](docs/remote-passive-survey-070-alpha2.md), [distributed link survey](docs/distributed-link-survey-070-alpha1.md) and [qualification checklist](docs/hardware-qualification-060.md).


**Previous candidate: 0.6.0-RC1.** Strict authenticated association is the default in the component and the reference gateway YAML. Upgrade gateway and all nodes together; do not rely on mixed alpha/RC firmware. Preserve NVS and keys (erasing epoch storage requires new keys). Target build, real Home Assistant and cumulative RF qualification remain pending. See [RC1 consolidation](docs/consolidation-060-rc1.md) and [qualification checklist](docs/hardware-qualification-060.md). The release notes below describe historical milestones, not upgrade instructions for RC1.

0.6.0-alpha15 reduces transient heap allocations and copies in schema fingerprints, descriptor decoding, state-only gateway updates and fragment reassembly. Wire format and YAML/NVS settings are unchanged. See [performance and memory](docs/performance-memory-060-alpha15.md). Target and cumulative RF qualification pending.

0.6.0-alpha13 adds a shared fixed-width property engine for Light, Cover and Climate state deltas, and sparse Light/Climate commands. Adaptive LZSS and airtime-based selection remain active. New delta and composite command markers replace previous layouts. Update gateway and all nodes together in the later cumulative deployment; no required YAML/NVS changes. See [generic properties](docs/generic-properties-060-alpha13.md).

0.6.0-alpha11 centralizes entity schemas, runtime read/command adapters, trait/state dispatch and native command mapping without changing existing RF payloads. See [entity engine](docs/entity-engine-060-alpha11.md) and [cumulative hardware qualification](docs/hardware-qualification-060.md). No YAML or NVS changes.

0.6.0-alpha10 adds the authorized core native Climate interface (HVAC modes, single/dual targets, current temperature, action and delta state); optional fan/swing/preset/humidity controls are deferred. See [native Climate](docs/native-climate-060-alpha10.md) and [cumulative hardware qualification](docs/hardware-qualification-060.md). Gateway-first upgrade.

0.6.0-alpha9 adds authorized native Cover entities, three-byte state, position/tilt and prioritized queued STOP. Gateway-first upgrade; see [native Cover](docs/native-cover-060-alpha9.md) and [entity abstraction and compression study](docs/entity-abstraction-compression-060-alpha9.md). Remote STOP is not an emergency stop.

0.6.0-alpha7 adds authorized native Select entities and optional per-sensor numeric / paired GPS distance thresholds for early updates. Existing catalogs without Select remain compatible; upgrade the gateway first. See [Select and event thresholds](docs/select-thresholds-060-alpha7.md).

0.6.0-alpha6 adds authenticated sparse state deltas for eligible event updates, tied to the last acknowledged snapshot and schema. Periodic all-state refresh and full descriptor recovery remain; a delta is used only if smaller. Upgrade gateway first, then nodes. Optional `delta_updates: false` selects alpha5-compatible behavior. See [delta state transport](docs/delta-state-060-alpha6.md).

0.6.0-alpha5 doubles the bounded catalog to 32 entities, 1280 bytes and eight fragments. The new descriptor preserves native ESPHome icons, entity categories and numeric state classes, including cumulative energy metadata. The updated gateway reads alpha4 descriptors unchanged; `extended_catalog: false` on a node selects the former 16/640 format. Update gateway first. The RF policy, keys, NVS and physical packet size remain unchanged. See [extended entity capacity and metadata](docs/extended-catalog-060-alpha5.md).

0.6.0-alpha4 introduces change-triggered state snapshots (Binary Sensor, authorized Switch/Number by default; numeric/text opt-in), coalescing, a configurable minimum early-update interval and actuator authorization diagnostics. The existing authenticated snapshot transport, PHY, airtime limits, YAML and frontend remain compatible. Update gateway first, then nodes. See [change-triggered state updates](docs/event-updates-060-alpha4.md).

0.6.0-alpha3 adds opt-in native Switch, Button and Number control and extended SF6–12 / ten LoRa bandwidths with profile admission bounded by nominal band edges and the 3.5 s estimated maximum frame airtime. Update gateway first, then all nodes; retain the current PHY until all nodes are updated. No mandatory YAML or card changes. See [actuators and extended PHY](docs/actuator-entities-060-alpha3.md).

0.6.0-alpha2 adds automatic binary and text sensors, typed telemetry and an explicit LABORATORY-only 25 kHz channel grid across 863–870 MHz (bandwidth-aware centres). **Update gateway first, then all nodes.** Preserve NVS, secrets and the bootstrap PHY. The card and existing YAML remain compatible. See [typed entities and laboratory channel plan](docs/typed-entities-060-alpha2.md).

0.6.0-alpha1 discovers public numeric ESPHome sensors automatically when the node has no `sensors:` mapping. Rebuild the node only; the 0.5.3-alpha2 gateway and card are unchanged. Manual mappings remain supported. See [automatic entity discovery](docs/automatic-entities-060-alpha1.md).

0.5.3-alpha2 adds passive structural header evidence for Proxy/Meshtastic/MeshCore and a configurable four-slot external PHY catalog (five total including the live Proxy PHY). These are candidate matches, not authenticated networks; no message decoding or identity export. Rebuild gateway only and replace `/config/www/lora-spectrum-card.js` with `frontend/lora-spectrum-card.js`; use `/local/lora-spectrum-card.js?v=053a2`. Remove the obsolete repository file `frontend/lora-survey-card.js`. Existing YAML and tracker remain compatible. See [alpha2 guide](docs/site-survey-053-alpha2.md).

UI2 adds a compact Site Survey table, absolute RSSI bars, animated scan state, completed-visit progress and a local Stop button. Replace the browser JS and use `/local/lora-spectrum-card.js?v=053a1ui2`. No gateway rebuild or Lovelace YAML change.

UI1 is a frontend-only fix for buttons that have never been pressed. Replace the browser JS and use `/local/lora-spectrum-card.js?v=053a1ui1`. No gateway rebuild or Lovelace YAML change.

0.5.3-alpha1 adds a finite, passive Site Survey of five candidate LoRa PHYs using the existing exclusive monitor lease. It records IRQ evidence and packet RSSI only, never payloads; candidate PHY activity is not a confirmed network identity. Gateway-only rebuild, existing YAML accepted. See [Site Survey alpha1](docs/site-survey-053-alpha1.md).

Alpha4 uses the field-benchmarked GFSK RX-only path for the shared gateway monitor: four acquisition profiles, runtime scan controls, bounded publication rate, session Max Hold and browser FPS. Gateway-only rebuild; existing YAML accepted. See [High Performance Spectrum Analyzer](docs/fast-monitor-052-alpha4.md) for migration, controls and qualification. RF-BENCH1 remains available as a diagnostic; its measured acquisition times are not guaranteed alpha4 performance.

Alpha3 replaces Hybrid slices with exclusive, continuous RX-only Monitor mode on the shared gateway SX126x. Start monitor until Stop or safety timeout (default 300 s); Single sweep returns automatically. The gateway makes no LoRa transmissions during Monitor. Uncoordinated remote nodes can still transmit and retry; their airtime remains subject to their own policy. No node firmware update from alpha1-fix1. See [Monitor mode](docs/monitor-mode-052-alpha3.md).

FIX1 corrects an Xtensa compilation error in the durable airtime checkpoint; no protocol, policy, NVS or YAML changes. Rebuild gateway and tracker. Run `python tests/test_airtime_portability.py` for the mixed unsigned-type regression.

Alpha1 adds laboratory-only volatile airtime override, control reserve, remote airtime diagnostics and an independent receive-only spectrum probe with a Lovelace card. See [airtime and survey guide](docs/airtime-and-survey-052-alpha1.md). RC6 adds bounded authenticated gateway-restart hints, idle airtime checkpointing and gateway budget diagnostics. See [RC6 qualification](docs/network-manager-051-rc6.md). RC5 consolidated the network manager: all shared controls are staged until a single Apply, with a finite modulation catalog for SCAN mode. See [RC5 network manager, controls and qualification](docs/network-manager-051-rc5.md).

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

RC3 adds unanimous channel migration for all enrolled members (including a single-member network), explicit offline membership removal, and individual authenticated rendezvous handoff without changing the existing network's operating frequency. **Update gateway first, then every node before attempting a migration.** Existing RC2/FIX1 nodes can continue basic telemetry on the existing channel during the update, but they do not understand the new transaction operations or off-bootstrap rendezvous handoff. No YAML or credentials change is required. Preserve NVS and the original API ports. Before upgrading a non-bootstrap installation with older rendezvous clients, return to bootstrap using the previous release, or arrange to update those nodes promptly.

Selecting a channel or changing modulation only stages the proposal. `LoRa apply network profile` starts one bounded PREPARE / COMMIT / VERIFY / FINALIZE transaction for the complete candidate PHY. All registered nodes must participate; offline or unassociated members block migration, and a missing READY cannot initiate retuning. NVS is updated only after all members have verified the new channel. See [RC3 transaction design and limitations](docs/unanimous-migration-051-rc3.md) and [RC2 registry architecture](docs/multi-node-051-rc2.md).

The 869.525 MHz field downlink failure is not resolved by this alpha. See [RF investigation](docs/rf-investigation-869525.md) and [site survey roadmap](docs/site-survey-roadmap.md). RC4 was compiled and one shared PHY transaction tested with one real node; full PHY/reboot and multi-node target integration remain pending. ESPHome 2026.11.x uses synchronous TX.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. The node automatically enumerates up to 32 eligible public numeric, binary and text sensors plus explicitly authorized Switch, Button and Number entities in total if `lora_api_node.sensors` is omitted; explicit manual numeric maps remain available. Native object IDs, names, units, device classes, icons, entity categories, numeric state class and decimal precision are reused in extended mode. The full descriptor must also fit 1280 bytes, including reserved worst-case text length; 32 is a count ceiling, not a guarantee for every combination of metadata. Set `extended_catalog: false` for the older 16-entity/640-byte descriptor. The native SX126x YAML describes the common bootstrap PHY. The radio manager offers a runtime channel selector within the qualified frequency plan and independently configurable local TX power. Both nodes validate their own channel allowlists. RC4 adds SF7–9, BW125/250, CR4/5–4/8 and preamble 8–32 in RENDEZVOUS mode. RC5 SCAN admits only a finite configurable catalog of four modulation presets, crossed with the locally permitted channels. Shared airtime and power caps remain conservative. Up to eight nodes can enroll and participate in the unanimous transaction. The eight-node resource and RF capacity are not yet qualified.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the RC6 and RC5 qualification guides for current limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
