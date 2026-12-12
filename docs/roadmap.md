# Roadmap

- 0.1.2: tested one-way radio transport and virtual API.
- 0.2.0: independent examples, optional legacy packages, delegated LAN mDNS (gateway update reported by user; confirm LAN discovery separately if needed).
- 0.3.0: initial backend abstraction, runtime gateway local TX power and proposed radio profiles, NVS persistence, virtual-node RSSI/SNR diagnostics (target qualification pending). Shared modulation remains locked until coordinated migration.
- 0.4.0: first bidirectional candidate: authenticated ACK/receipt, bounded retries, compact telemetry, confirmed remote power/interval/snapshot controls, downlink diagnostics and fixed-profile duty budget. First authenticated hardware exchange confirmed; synchronous driver retained.
- 0.4.1: standalone commands for always-listening nodes, bounded queue/retry, ping/latency, explicit RF policies and configured capability advertisement. Host tests and simulated transport pass; target qualification pending.
- 0.4.2: shared completion scheduler, optional new native async driver, persistent snapshot watermark and airtime ceiling, retry jitter. Host qualification passed; user reported all 0.4.2 hardware tests OK. Multi-node enrollment and full collision scheduling remain open.
- 0.5.0: authenticated request/offer/confirm on the common bootstrap PHY, fresh session keys, automatic rediscovery, compatibility admission switch. Both simulated driver paths pass; on-air qualification pending.
- Discovery channel windows / profile scanning: deferred to coordinated migration. A single transceiver cannot listen to operating and discovery profiles simultaneously.
- 0.5.1: transactional profile changes, recovery, persisted profile state and enrollment; individually adjustable TX power.
- 0.6.0: automatic discovery of non-internal ESPHome entities and selected actuator types, confirmed command results.
- 0.7.0: multiple independently identified nodes, per-node credentials, airtime budget, adaptive power and more efficient metadata/state updates.
- Advanced / after reliable bidirectional transport: radio firmware transfer with resumable chunks, signature verification, inactive OTA partition, rollback and power/airtime safeguards. Prototype a native OTA ingress separately; never pretend the remote flash succeeded before confirmation.
- 1.0.0: end-to-end stability and deployment qualification.

Keep the API proxy isolated from the radio backend; favor native SX126x while sufficient. Review the breaking driver changes before targeting ESPHome 2026.12.x. The tracker is the first reference client, not a constraint on the component architecture. Discovery over LAN and discovery over LoRa are separate mechanisms.
