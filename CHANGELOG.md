# Changelog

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
