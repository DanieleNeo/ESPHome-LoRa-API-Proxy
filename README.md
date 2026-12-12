# ESPHome LoRa API Proxy — 0.5.1-rc1-fix1

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

0.5.1-rc1 introduces a native channel Select, actual coordinated frequency changes, trial verification, bootstrap recovery and persisted channel preference, with periodic discovery windows. See [channel migration and qualification](docs/channel-migration-051.md). The 0.5.0 association and restart recovery were hardware-validated in the preceding user tests. Upgrade gateway first (OTA), tracker second (USB), then test channel migration. Add `gateway_id: virtual_gateway` under `lora_radio` and use `delta: 0.5` for the three integer gateway counters, or use the updated examples. Keep all existing credentials, hardware pins and NVS. Host tests pass; target compilation and real RF qualification of this candidate remain pending. ESPHome 2026.11.x uses synchronous TX.

FIX1 adds a corrected channel selector rollback, targeted migration diagnostics and an optional SCAN discovery mode without gateway rendezvous windows. Default configurations remain RENDEZVOUS. The hardware uplink succeeded on 869525 kHz but downlink verification failed; FIX1 is a diagnostic/recovery candidate, not a proven RF fix. See [discovery modes and migration safety](docs/discovery-modes-and-migration-safety.md). The multi-node registry and unanimous migration are now prerequisites for full PHY migration; this release remains single-node.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. The node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The native SX126x YAML describes the common bootstrap PHY. The radio manager offers a runtime channel selector within the qualified frequency plan and independently configurable local TX power. Both nodes validate their own channel allowlists. Frequency-only migration is implemented; bandwidth, SF, CR and preamble remain fixed, as do the conservative shared airtime and power caps. Only one remote node can be active.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the 0.5.1-rc1 qualification guide for limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
