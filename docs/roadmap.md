# Roadmap

- 0.1.2: tested one-way radio transport and virtual API.
- 0.2.0: independent examples, optional legacy packages, delegated LAN mDNS (this release, target qualification pending).
- 0.3.0: backend abstraction, runtime gateway radio controls and diagnostics; implement bounded regional profiles and persist validated settings. No live change of shared modulation until coordinated migration is available.
- 0.4.0: bidirectional authenticated control, ACK, asynchronous TX, node join and discovery channel windows. Preserve explicit radio duty-cycle/ERP budget. A single transceiver cannot listen to the operating and discovery profiles simultaneously.
- 0.5.0: transactional profile changes, recovery, persisted profile state and enrollment; individually adjustable TX power.
- 0.6.0: automatic discovery of non-internal ESPHome entities and selected actuator types, confirmed command results.
- 0.7.0: multiple independently identified nodes, per-node credentials, airtime budget, adaptive power and more efficient metadata/state updates.
- 1.0.0: end-to-end stability and deployment qualification.

Keep the API proxy isolated from the radio backend; favor native SX126x while sufficient. Review the breaking driver changes before targeting ESPHome 2026.12.x. The tracker is the first reference client, not a constraint on the component architecture. Discovery over LAN and discovery over LoRa are separate mechanisms.
