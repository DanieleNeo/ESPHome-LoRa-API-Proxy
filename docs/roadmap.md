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
- 0.5.1-rc1-fix2: automatic channel migration on explicit Select control; RF investigation of 869.525 MHz; no protocol change.
- 0.5.1-rc2: persistent multi-node membership, per-node sessions and transport state, bounded registry, independent API endpoints, FIX2 cumulative. Multi-member migration blocked pending unanimous protocol. Host three-node tests pass in both discovery modes; user reported target compilation, multi-node hardware qualification pending.
- 0.5.1-rc3: unanimous PREPARE/COMMIT/VERIFY/FINALIZE and durable reconciliation; explicit offline membership removal, authenticated rendezvous handoff, all registered members including offline nodes. See [RC3](unanimous-migration-051-rc3.md). Target and multi-node RF qualification pending.
- 0.5.1-rc4: qualified shared modulation migration (SF7–9/BW125–250/CR4/5–4/8/P8–32) in RENDEZVOUS, profile-aware airtime and retry deadlines; host tests pass; user logs confirm target build and one shared PHY migration, all profiles and non-default PHY reboot not yet qualified. SCAN still fixed modulation. See [RC4](phy-migration-051-rc4.md).
- 0.5.1-rc5: unify shared profile Apply, remove Select auto-apply, finite configurable SCAN catalog with preferred-PHY recovery and full PHY diagnostics. See [RC5](network-manager-051-rc5.md).
- 0.5.1-rc6: bounded authenticated restart hints, idle airtime checkpoint and gateway budget diagnostics; both simulated TX backends pass. See [RC6](network-manager-051-rc6.md).
- 0.5.1: complete hardware qualification of the network manager; wider PHY bounds remain an optional later qualification. A single transceiver cannot listen to both channels simultaneously.
- 0.5.2-alpha1: laboratory-only volatile override, control reserve, remote airtime diagnostics; independent RX-only sweep probe and Lovelace card. Host tests pass; target and live HA/RF qualification pending. See [alpha1 guide](airtime-and-survey-052-alpha1.md).
- 0.5.2-alpha2: optional shared gateway survey on the legacy SX126x (Hybrid slices and bounded Single sweep), restoration guard and updated card. User reports shared scan and HA card work. See [alpha2 guide](shared-survey-052-alpha2.md).
- 0.5.2-alpha3: replace Hybrid with exclusive continuous Spectrum Monitor and bounded single sweep; zero gateway TX while monitoring, automatic restoration, unchanged node wire. See [Monitor mode](monitor-mode-052-alpha3.md).
- 0.5.2-rf-bench1: field benchmark completed on ESP32-S3; shared GFSK acquisition 0.235–1.74 s for 1–32 samples over 141 bins; full driver replacement deferred.
- 0.5.2-alpha4: high-speed shared GFSK monitor, four presets, runtime controls, capped publication, session Max Hold; host 1000-sweep simulation passed, target qualification pending. See [alpha4](fast-monitor-052-alpha4.md).
- 0.5.2: qualify standalone and shared analyzer and channel survey against physical measurements; coordinated long network suspension, native async shared support and per-sub-band accounting remain open.
- 0.5.3: bounded one-shot Site Survey in the same exclusive Monitor ownership model, returning automatically to Operational; passive network survey and protocol detection for LoRa API Proxy, Meshtastic and MeshCore; see [site survey roadmap](site-survey-roadmap.md).
- 0.6.0: automatic discovery of non-internal ESPHome entities and selected actuator types, confirmed command results.
- 0.7.0: distributed site survey and channel recommendations, multi-node scaling and qualification, per-node credentials, airtime budget, adaptive power and more efficient metadata/state updates.
- 0.8.x / after reliable bidirectional transport: radio firmware transfer with resumable chunks, signature verification, inactive OTA partition, rollback and power/airtime safeguards. Prototype a native OTA ingress separately; never pretend the remote flash succeeded before confirmation.
- 1.0.0: end-to-end stability and deployment qualification.

Keep the API proxy isolated from the radio backend; favor native SX126x while sufficient. Review the breaking driver changes before targeting ESPHome 2026.12.x. The tracker is the first reference client, not a constraint on the component architecture. Discovery over LAN and discovery over LoRa are separate mechanisms.
