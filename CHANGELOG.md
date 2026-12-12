# 0.5.0 — Authenticated radio discovery (hardware candidate)

- Client-initiated network discovery on the fixed 868.3 MHz bootstrap PHY. `network_id` selects a network; the existing shared radio key authenticates it.
- Three-message request/offer/confirm handshake, with durable boot epochs and fresh sequence challenges. The first descriptor ACK confirms the association to the node.
- New discovery v3 and associated telemetry v4; session-specific data and directional control keys. Old commands and data cannot authenticate after a new association.
- Automatic rediscovery after unanswered snapshots; bounded candidate lifetime, retry backoff and existing durable airtime budgeting.
- Gateway can still serve legacy firmware during upgrade; `require_association: true` disables legacy admission. New clients do not silently downgrade.
- Optional generic `Radio association active` diagnostic. Keep native LAN mDNS and virtual API identity unchanged.
- One node remains supported; no frequency retune, active PHY scan, multi-gateway selection policy, independent per-node credentials or coordinated profile migration in this release.
- Host regression and both simulated driver paths tested; target ESPHome compilation and RF qualification pending. See `docs/radio-discovery-050.md`.

# 0.4.2 — Transport consolidation (hardware candidate)

- Unified TX admission/completion scheduling. New native SX126x async API supported conditionally; ESPHome 2026.11.x retains its synchronous backend.
- Preserve protocol v1/v2 and existing configuration/entity IDs. Accept newer borrowed packet views.
- Durable airtime ceiling in NVS, conservative restored debt, coalesced writes and TX admission guard.
- Durable single-node snapshot replay watermark; commit validated snapshots before publication, reject previous sequences after gateway restart.
- Retry jitter, incomplete-assembly retry after timeout, busy-radio deferral and completion-based deadlines.
- Expanded host transport simulation for both driver APIs, including BUSY, failed TX completion and persistence failure cases. Real hardware qualification pending.
- See `docs/transport-042.md` for migration, endurance and remaining limitations.

# 0.4.1 — Immediate downlink and RF policies (hardware candidate)

- Independent authenticated downlink for always-listening nodes; bounded FIFO (four pending plus one active), three attempts, receipt correlation and timeout reporting. Legacy 0.4.0 nodes retain piggyback behavior.
- Extended receipt announces configured hardware ceiling, effective TX limit and RF policy. Node enforces its local cap; virtual Number bounds update on capability handshake. EU868, LICENSED and LABORATORY policies; fixed bootstrap modulation, conservative rolling-hour duty budget, configurable initial TX power.
- LoRa ping button, command latency sensor, elapsed time/attempt count in status, faster extra snapshot request. Confirmed settings only; cached receipts cannot overwrite newer state.
- Separate command/ACK replay guards within the gateway epoch, durable node epoch binding, comments across legacy and new critical code paths. Gateway replay registry and airtime accounting remain RAM-only.
- Added host protocol/policy tests and a deterministic real-component transport simulator (OpenSSL AES-GCM/HMAC, fake radio/NVS). Target ESPHome build, on-air timing and driver behavior pending. Upgrade gateway first, node second; no file removals.

# 0.4.0 — Bidirectional network (hardware candidate)

- Authenticated v2 ACK/command/receipt frames, directional sender-derived keys, gateway NVS epoch, bounded retry and duplicate handling.
- Full descriptors followed by compact states, periodic full refresh and recovery on missing ACK.
- Virtual Number controls for TX power and interval, snapshot Button, command status text and downlink RSSI/SNR; old tracker remains read-only on the new gateway.
- Persist node power/interval, adapt availability timeout, rolling fixed-profile airtime budget and suppress repeated gateway counters.
- Update both standalone and optional package YAMLs. Gateway first (OTA), tracker second (USB). No required file deletion.
- ESPHome 2026.11.3 native radio TX is still synchronous. Hardware compilation, authentication, radio timing, persistence, real HA controls and reboot recovery await qualification; gateway replay state and airtime ledger are RAM only. Multi-node, scan/migration, async driver, selective fragment retries and OTA remain open.

# Changelog

## 0.3.1 — YAML ID collision fix

- Rename the SX126x instance ID to `sx1262_hw` in standalone and legacy package configurations; update all references and documentation.
- Add structural checks against integration-name ID collisions. No C++ or wire changes; gateway runtime banner remains 0.3.0.
- ESPHome target validation and compilation pending.

## 0.3.0 — Gateway radio profile controller

- Added optional `lora_radio` gateway component, native SX126x backend, validated staged EU868 subset, NVS profile storage and automatic native Number/Button/TextSensor controls.
- Save applies only local TX power; shared modulation changes deliberately remain pending until coordinated migration. No radio downlink is sent by this release.
- Virtual devices now expose gateway-derived RSSI/SNR diagnostics with stable collision-safe IDs. Standalone gateway example replaces tracker-specific diagnostics with general node counts. Legacy YAML methods retained.
- Node and wire protocol unchanged; one-node capacity retained. Target ESPHome 2026.11.2 / IDF 5.5.6.
- Host regression and structural checks; actual ESPHome codegen/firmware and hardware persistence/control verification pending.

## 0.2.0 — Standalone YAML and virtual mDNS

- Complete standalone proxy/tracker examples; Git supplies components only. Legacy packages optional.
- Delegated mDNS hostname and service for the authenticated online node; stable MAC and port, refresh/withdraw/retry lifecycle. Configurable `mdns_discovery` (default true).
- Existing wire protocol, node firmware and radio settings unchanged. Existing gateway YAML still works; tracker does not need updating.
- Host discovery lifecycle and YAML structural tests; ESP-IDF compilation and actual HA discovery pending.

## 0.1.2 — Correzione compilazione ESPHome 2026.11.2

- Rimosso `override` dal distruttore del gateway: `Component` non ha un distruttore virtuale.
- Corrette cinque segnalazioni `-Wmisleading-indentation` senza modificare il flusso di esecuzione.
- Aggiornato il numero di versione riportato nei log del gateway.
- Nessuna modifica a YAML, tracker, protocollo radio o credenziali OTA.
- Test host e verifica strutturale Git eseguiti; compilazione ESP-IDF completa da verificare.

## 0.1.1 — Distribuzione Git

- Entry point remoti per gateway e tracker, con package e componenti dallo stesso repository/ref.
- Configurazioni firmware spostate in `packages/` e segreti risolti localmente.
- Entry point locali per sviluppo e test nel checkout Git.
- Git ignore, normalizzazione LF, istruzioni push/tag e verifica strutturale automatica.
- Nessuna modifica al codice C++, al protocollo radio, ai pin o alle impostazioni firmware.

## 0.1.0

- Baseline sperimentale di gateway e tracker, registro dinamico e proxy API.
