# Roadmap

- 0.1.2: tested one-way radio transport and virtual API.
- 0.2.0: independent examples, optional legacy packages, delegated LAN mDNS (gateway update reported by user; confirm LAN discovery separately if needed).
- 0.3.0: initial backend abstraction, runtime gateway local TX power and proposed radio profiles, NVS persistence, virtual-node RSSI/SNR diagnostics (target qualification pending). Shared modulation remains locked until coordinated migration.
- 0.4.0: first bidirectional candidate: authenticated ACK/receipt, bounded retries, compact telemetry, confirmed remote power/interval/snapshot controls, downlink diagnostics and fixed-profile duty budget. First authenticated hardware exchange confirmed; synchronous driver retained.
- 0.4.1: standalone commands for always-listening nodes, bounded queue/retry, ping/latency, explicit RF policies and configured capability advertisement. Host tests and simulated transport pass; target qualification pending.
- 0.4.2: shared completion scheduler, optional new native async driver, persistent snapshot watermark and airtime ceiling, retry jitter. Host qualification passed; user reported all 0.4.2 hardware tests OK. Multi-node enrollment and full collision scheduling remain open.
- 0.5.0: authenticated request/offer/confirm on the common bootstrap PHY, fresh session keys, automatic rediscovery, compatibility admission switch. Both simulated driver paths pass; user logs confirm successful association and rediscovery after gateway restart.
- 0.5.1-rc1: frequency-only migration, qualified channel Select, independent local channel policies, verification and bootstrap recovery, saved preferred channel and opportunistic discovery windows. Host tests pass; hardware qualification pending.
- 0.5.1-rc1-fix1: diagnostic/recovery candidate after hardware downlink verification failure; selector rollback and alternative SCAN mode (default RENDEZVOUS).
- Next architecture gate (0.5.1-rc2): persistent multi-node membership, per-node session/registry/transport state, and unanimous prepare/commit/verify migration with rollback; all enrolled nodes must confirm. Hardware qualification of frequency changes remains open. See [migration safety contract](discovery-modes-and-migration-safety.md).
- 0.5.1 follow-up: only after the multi-node migration gate, full modulation migration (BW/SF/CR/preamble), profile-aware airtime and retry deadlines, broader channel policies, faster authenticated reboot announcement and further on-air qualification. A single transceiver cannot listen to both channels simultaneously.
- 0.6.0: automatic discovery of non-internal ESPHome entities and selected actuator types, confirmed command results.
- 0.7.0: multi-node scaling and qualification, per-node credentials, airtime budget, adaptive power and more efficient metadata/state updates.
- Advanced / after reliable bidirectional transport: radio firmware transfer with resumable chunks, signature verification, inactive OTA partition, rollback and power/airtime safeguards. Prototype a native OTA ingress separately; never pretend the remote flash succeeded before confirmation.
- 1.0.0: end-to-end stability and deployment qualification.

Keep the API proxy isolated from the radio backend; favor native SX126x while sufficient. Review the breaking driver changes before targeting ESPHome 2026.12.x. The tracker is the first reference client, not a constraint on the component architecture. Discovery over LAN and discovery over LoRa are separate mechanisms.
