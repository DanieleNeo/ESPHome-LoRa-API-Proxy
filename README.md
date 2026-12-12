# ESPHome LoRa API Proxy — 0.4.2

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

0.4.2 consolidates the 0.4.1 immediate-command transport: common TX completion scheduling, optional native async backend (newer SX126x API), persistent airtime debt and snapshot replay watermark. See [0.4.2 upgrade and qualification](docs/transport-042.md). Upgrade the gateway first (OTA), tracker second (USB). Keep the existing YAML, Wi-Fi/API/OTA/radio credentials, GPIO, node identity and NVS. No Home Assistant custom integration is required. Host tests pass; actual target compilation and on-air qualification of 0.4.2 are pending. ESPHome 2026.11.x still uses synchronous TX; the new async API is a compatibility candidate, not an instruction to upgrade a remote gateway to a prerelease.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. In 0.4.2 the node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The radio hardware and operational settings are still declared with the native `sx126x` component. Both endpoints must match. The gateway controller can stage and save a proposed radio profile and apply local TX power only. Shared modulation stays at the bootstrap profile until migration is implemented. Discovery over LoRa is planned separately.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the 0.4.2 qualification guide for limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
