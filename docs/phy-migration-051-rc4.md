# Shared PHY migration — 0.5.1-rc4

> Historical release notes: RC5 replaces the automatic frequency Apply and fixed-modulation SCAN; see [RC5](network-manager-051-rc5.md).

## Upgrade and qualification scope

Baseline: 0.5.1-rc3-fix1 (compiled and tested with one real tracker). Update the gateway then all clients before changing modulation. Return to the bootstrap PHY first if practical. Keep existing YAML, MAC/port registration, secrets, and NVS. A downgrade after changing modulation should first return the network to the full bootstrap PHY; older firmware cannot interpret the packed PHY record or the new handoff extension.

This is a bounded **release candidate**, not a full hardware qualification. The existing ten-channel plan remains unchanged. Operating profiles in RENDEZVOUS mode allow BW125/250, SF7–9, CR4/5–4/8 and preamble 8–32 symbols. Bandwidth must fit strictly inside the qualified subband; in particular 869525 kHz is accepted at BW125 but not BW250. The channel list is static in Home Assistant; an invalid combination is rejected before any transaction, not silently coerced. SF10–12 and other bandwidths are outside the RC4 qualification set, not a chip limitation. The native ESPHome 2026.11.3 synchronous driver has a 4000 ms TX timeout. A larger profile set requires additional timing, fragmentation and RF qualification. The largest RC4 frame (194 bytes) is conservatively budgeted at 1634 ms for SF9/BW125/CR4/8/P32. The 869525 kHz field downlink anomaly is unresolved.

SCAN remains frequency-only with the fixed modulation (BW125/SF7/CR4/5/P8). It explicitly refuses a modulation change, rather than leaving a rebooted node with an unbounded PHY search. A future mutually configured finite PHY catalog is needed for scanning different modulation profiles without gateway windows. RENDEZVOUS retains the fixed complete bootstrap PHY, including when its frequency equals the operating frequency but modulation differs.

## Controls

- Channel Select starts the existing unanimous transaction immediately and preserves the current committed modulation.
- Proposed bandwidth, spreading factor, CR denominator and preamble are staged independently. `LoRa apply modulation profile` submits them as a single transaction on the current operating channel. A rejected request restores the proposed modulation to the active one. If a staged edit is followed by a frequency migration, the modulation proposal is resynchronized at the end of that migration; select frequency first, then stage modulation.
- `LoRa return to bootstrap channel` returns the complete network PHY to 868300 kHz / SF7 / BW125 / CR4/5 / P8, not merely the frequency.
- TX power remains local and separately persisted. The gateway and node native driver's power-only reconfigure keeps the current PHY.
- The membership action Text Sensor is initialized to `Idle - No membership action`. Its name is intentionally unchanged to preserve HA identity. Profile status refers to the saved local power and staged modulation; migration status describes the network transaction.
- No UI change can bypass the frozen, durable membership check. Offline/unassociated members block migration, and commands remain authenticated. Controls may be present in SCAN mode but requests for variable modulation are rejected with an explicit status.

## Wire and persistence

RC3 frequency-only operations 6–9 remain available for fixed modulation. RC4 uses distinct operation IDs 10–13 (ProfilePrepare, ProfileCommit, ProfileVerify, ProfileFinalize) whenever old or new modulation is non-default. Old peers reject the unknown operations, so no peer can interpret a packed PHY as a frequency-only token. All four stages carry the same positive 32-bit value. Bits 15–29 hold the transaction ID (1–32767); bit 14 is the profile marker; bits 0–3 encode channel index, bit 4 BW250, bits 5–6 SF minus 7, bits 7–8 CR denominator minus 5, bits 9–13 preamble minus 8. The gateway caps the transaction counter at 32767 per boot; authenticated session keys and epoch/sequence still apply. The node independently validates each proposed PHY against its channel mask and the mode. Verification checks the whole PHY before finalization. RC3 transaction recovery rules still apply.

The `lap_channel/preferred` NVS uint32 retains raw kHz for fixed modulation and stores the canonical marked PHY code for a non-default modulation. This is one durable decision, not separate NVS writes for each field. RC3 raw kHz records remain readable. The physical RX profile during a rendezvous window is independent of the committed operating PHY. Authenticated JOIN_OFFER extension marker 3 carries the full packed operating PHY; marker 2 remains used for frequency-only handoff. The client confirms on bootstrap, then tunes to the offered PHY and sends its descriptor. No operating profile is stored independently by the node; it recovers via authenticated discovery.

## Timing and airtime

The standard explicit-header LoRa symbol-duration formula includes CRC, payload bytes, preamble, CR and low-data-rate optimization, rounded upward in milliseconds plus 10 ms margin. The durable ledger charges the actual tuned PHY before each attempted transmission, including joins on bootstrap, rather than charging the committed network PHY during a rendezvous window. No debt is forgiven on retune or reboot. Expiry has a four-second guard. The conservative single rolling-hour budget and local power policy are unchanged (EU868 sample 1%, 10 dBm); subband-specific accounting and higher power authorization are not part of this release.

Receipt receive guards, retries, snapshot ACK deadlines and group phase deadlines grow with the applicable PHY. Profile-transaction prepare/trial leases are 150/180 seconds; RC3 frequency-only leases remain 90/120 seconds. Admission, verification and timeout remain bounded. High airtime or repeated loss can cause a migration to be rejected or rolled back; the budget is never bypassed. The legacy backend still blocks its task while transmitting, so high SF can increase ESPHome long-operation warnings. The async backend is tested against a stub only.

## Test and field checklist

Host regression compiles the actual gateway/node and manager with simulated radios that require matching frequency, BW, SF, CR and preamble for delivery, simulated NVS, and OpenSSL AES-GCM/HMAC. New tests include exhaustive qualified PHY encoding/decoding and the driver timeout bound, different profile on the same frequency, staging and Apply, three members, admission of a third member via the fixed rendezvous PHY, directed local power on the changed PHY, missing VERIFY rollback, restart from persisted profile, full bootstrap return, rejection in SCAN mode and membership status initialization. Both synchronous and asynchronous simulated backends are run. The simulation requires exact PHY equality as a conservative abstraction; it does not model actual LoRa capture, CRC/interference, driver delays, flash writes or TCP/mDNS on real hardware.

1. Compile and update both devices using the unchanged YAML; check membership status and bootstrap association.
2. At 868300 kHz try SF8, then SF9 (BW125/CR4/5/P8), with a ping and snapshot after each Apply. Watch durable airtime and latency.
3. Try CR4/6, preamble 12, and BW250 while remaining near the centre of 868.0–868.6 MHz; check snapshots and ping. Invalid combinations must be rejected.
4. Return to bootstrap with the dedicated button. Try rebooting each device separately on a non-default profile; check authenticated handoff and stable API identity.
5. Leave multi-node RF integration, 869525 investigation, SCAN variable-PHY catalog and target qualification open until measured.

Reference native driver (exact tested target version's source, not a completed ESP-IDF build): https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/sx126x/sx126x.h and https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/sx126x/sx126x.cpp.
