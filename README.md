# ESPHome LoRa API Proxy — 0.5.0

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

0.5.0 adds authenticated client-initiated discovery and association on the shared bootstrap channel. A fresh request/offer/confirm exchange derives independent session keys for telemetry and controls. The client automatically searches again after unanswered snapshots. See [0.5.0 upgrade and qualification](docs/radio-discovery-050.md). Upgrade the gateway first (OTA), tracker second (USB). Existing YAML works because discovery defaults on with network ID `home`; keep Wi-Fi/API/OTA/radio credentials, GPIO, node identity and NVS. A new gateway accepts legacy nodes during rollout, but a discovery-enabled node requires a new gateway. After both are qualified, enable `require_association` if desired. Host tests pass; target compilation and on-air qualification of 0.5.0 are pending. ESPHome 2026.11.x still uses synchronous TX; the new async API is a compatibility candidate.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. In 0.5.0 the node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The radio hardware and operational settings are still declared with the native `sx126x` component. Both endpoints must match. The gateway controller can stage and save a proposed radio profile and apply local TX power only. Shared modulation stays at the bootstrap profile until migration is implemented. Discovery over LoRa now verifies the gateway and the bootstrap profile; physical frequency migration and automatic scanning of multiple PHY profiles are not implemented yet. Only one remote node can be active.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the 0.5.0 qualification guide for limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
