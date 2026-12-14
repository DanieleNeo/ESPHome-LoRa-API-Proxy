# ESPHome LoRa API Proxy — 0.6.0-alpha9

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
