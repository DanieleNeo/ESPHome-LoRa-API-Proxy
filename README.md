# ESPHome LoRa API Proxy — 0.4.1

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

0.4.0 was compiled and exercised on ESPHome 2026.11.3 / ESP-IDF 5.5.6; the first authenticated bidirectional exchange was confirmed on real devices. 0.4.1 adds standalone commands, bounded queue/retries, ping and command latency, authenticated node capability advertisement and explicit per-installation RF policies. See [0.4.1 upgrade and qualification](docs/immediate-commands.md). Upgrade the gateway first (OTA), tracker second (USB). Preserve Wi-Fi/API/OTA/radio credentials, GPIO, node identity and NVS. No Home Assistant custom integration is required. Target compilation and on-air qualification of 0.4.1 are pending.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. In 0.4.1 the node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The radio hardware and operational settings are still declared with the native `sx126x` component. Both endpoints must match. The gateway controller can stage and save a proposed radio profile and apply local TX power only. Shared modulation stays at the bootstrap profile until migration is implemented. Discovery over LoRa is planned separately.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the 0.4.1 qualification guide for limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
