# ESPHome LoRa API Proxy — 0.4.0

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

0.3.1 was compiled and exercised on ESPHome 2026.11.3 / ESP-IDF 5.5.6. 0.4.0 is a first bidirectional hardware candidate: confirmed remote power and interval controls, snapshot button, command status, downlink diagnostics, ACK/retry and compact telemetry. See [the upgrade instructions and qualification checklist](docs/bidirectional.md). The gateway must be upgraded before the node. **Both YAMLs must be updated for bidirectional operation.** OTA for the gateway remains unchanged; tracker firmware is flashed via USB. Keep Wi-Fi/API/OTA/radio credentials, GPIO and node identity; do not erase NVS. No Home Assistant custom integration is required.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. In 0.4.0 the node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The radio hardware and operational settings are still declared with the native `sx126x` component. Both endpoints must match. The gateway controller can stage and save a proposed radio profile and apply local TX power only. Shared modulation stays at the bootstrap profile until migration is implemented. Discovery over LoRa is planned separately.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
