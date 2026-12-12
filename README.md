# ESPHome LoRa API Proxy — 0.5.1-rc2

An experimental native ESPHome API proxy for radio-only devices. The first tested client is the Heltec Wireless Tracker. Home Assistant uses its standard ESPHome integration, without MQTT or custom HA code.

## Status / update

RC2 adds a persistent registry of up to eight independently associated nodes, distinct virtual API ports and per-peer transport state. It includes FIX2 (automatic migration from the channel Select) cumulatively over FIX1. No YAML or node wire-format change is required: update the gateway first; the existing FIX1 node firmware can remain installed. Keep credentials, hardware pins and NVS. With two or more registered nodes, channel changes are intentionally blocked until RC3 implements unanimous migration. RENDEZVOUS admits new members on bootstrap; SCAN admits on the current operating channel. Read [RC2 architecture, limitations and qualification](docs/multi-node-051-rc2.md).

The 869.525 MHz field downlink failure is not resolved by RC2. See [RF investigation](docs/rf-investigation-869525.md) and [site survey roadmap](docs/site-survey-roadmap.md). Host tests pass; target compilation and multi-node RF/mDNS qualification are pending. ESPHome 2026.11.x uses synchronous TX.

Copy `proxy.yaml` and `tracker.yaml` from the repository (or adapt them); no required packages. `*.local.yaml` are local development variants. `packages/` are optional legacy examples. Use `external_components` with a pinned Git ref for stable deployments; `refresh: always` while testing. Existing installations must keep their actual IP/fallback AP configuration. `secrets.example.yaml` lists required values. Never commit actual secrets.

## Custom devices

Declare your own sensors, GPIO, automations, displays and network settings in each YAML. The gateway has no list of remote sensors. The node still explicitly maps 1–16 numeric sensors in `lora_api_node.sensors`, and the full descriptor snapshot must fit 639 bytes before the modern marker. Names, device classes, units and stable object IDs remain explicit. Automatic sensor enumeration and other entity types are planned, not implemented. The native SX126x YAML describes the common bootstrap PHY. The radio manager offers a runtime channel selector within the qualified frequency plan and independently configurable local TX power. Both nodes validate their own channel allowlists. Frequency-only migration is implemented; bandwidth, SF, CR and preamble remain fixed, as do the conservative shared airtime and power caps. Up to eight nodes can enroll; multi-node RF migration remains blocked in RC2.

## Tests

`python tests/run_host_tests.py` (C++17 compiler) and `python tests/check_distribution.py` (PyYAML). These test codec, reassembly, descriptor/compact telemetry, control messages, duplicate guard, airtime budget, protocol discovery lifecycle with a fake mDNS backend, staged profiles and a fake radio backend, and structural YAML equivalence. No target firmware build or multicast test is performed by these scripts. Run `python tests/test_policy.py` for RF policy rules, and optionally `python tests/run_transport_sim.py` on Linux with g++ and OpenSSL development headers for the actual gateway/node C++ over simulated radio and NVS. See the 0.5.1-rc1 qualification guide for limitations.

See `docs/protocol.md`, `docs/distribution.md`, `docs/discovery.md` and `docs/roadmap.md`.

See `docs/radio-control.md` for gateway controls, restrictions and qualification. Radio OTA is a future feature; see `docs/radio-ota.md`.
