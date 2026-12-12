# 0.4.0 — Bidirectional network, first hardware candidate

> Historical 0.4.0 behavior is retained below; for the current release see [0.4.1 immediate commands and RF policy](immediate-commands.md).

## Scope and upgrade

Use ESPHome 2026.11.3 / ESP-IDF, with the qualified fixed profile: 868.3 MHz, SF7, BW125, CR4/5, preamble 8, CRC on, explicit header, sync 0x1424. Do not edit the physical radio profile yet. The control budget assumes those settings; it is not a general EU868 regulatory engine. Check actual ERP, all other transmissions in the sub-band and applicable local rules. No other sender may use the same radio independently of this component. Power is capped at 10 dBm conducted in the sample; reduce it if antenna gain requires it. This release is one gateway / one registered node / one shared secret, not multi-node pairing.

1. Tag the working 0.3.1 commit. Apply the incremental archive at repository root and push. No deletions.
2. Copy the new standalone example YAMLs into Device Builder (or apply the small changes below). Retain the current Wi-Fi, OTA password, API and radio keys, IP settings, node names and MAC identity. Never erase tracker NVS or regenerate keys for this upgrade.
3. Gateway: add `radio_id: sx1262_hw` in `lora_api_gateway`, keep SX126x `rx_start: true`. Optional `delta: 1` on count sensors suppresses repeated publications. Update via OTA first. The new gateway still accepts the old node's unmarked v1 snapshots in read-only mode.
4. Tracker: set `sx126x.rx_start: true` and route `on_packet` to `id(radio_node).receive_packet(x, rssi, snr)`. Compile and flash by USB, preserving NVS. A new node cannot send usable telemetry to a 0.3.x gateway. Update the gateway first.
5. Reload the existing tracker integration in HA if the new entities do not appear on reconnect; do not delete the working device registration. Its MAC and original entity keys are unchanged.

## Transport

The existing encrypted fragmented snapshot envelope (v1) is retained. A leading zero indicates a 0.4 full descriptor + values; `00 00` indicates compact ordered values with a 32-bit descriptor fingerprint. A full description is sent on boot and every tenth snapshot; values-only updates start after the first authenticated ACK. If no ACK arrives after bounded retries, the node sends a new full snapshot, with a new sequence, after a recovery delay. A gateway reboot clears its descriptor cache, so it will not acknowledge unknown compact updates. It recovers on the next full descriptor; no fabricated states.

A completed snapshot opens a response opportunity. The gateway waits 250 ms before sending a v2 authenticated ACK with at most one queued command; it then waits for a receipt. The node stays in RX mode, accepts responses addressed to its MAC/current epoch/current snapshot, executes a new command once, and sends a receipt including actual settings and downlink signal measurements. Repeated responses reuse the exact same ciphertext and return the cached receipt, without re-executing the command. The node retries an unchanged snapshot up to twice after an 8.5 s timeout; the gateway attempts its response up to three times (plus bounded duplicate-triggered responses). ACKs indicate application processing, not just radio TX success. Fragment recovery resends the whole message; selective ACK is future work.

Control keys are HMAC-SHA256 derived from the root key, direction label and full sender MAC. AES-GCM uses the existing authenticated header and epoch/sequence/fragment nonce. A separate NVS boot epoch is reserved on the gateway; the node retains the legacy boot epoch. Never reuse these keys after wiping the epoch storage; rotate the radio key on both devices if NVS is erased. Replay guard and registry state are in RAM; gateway replay prevention across reboot is not yet complete. Shared-key peers are trusted; this is not multi-node enrollment/security. No claims of independent security audit.

## Virtual API

- `LoRa TX power`: Number -3..10 dBm, step 1.
- `LoRa transmission interval`: Number 60..600 seconds, step 1 (default 180).
- `LoRa request snapshot`: Button. A command queued until the next uplink requests an extra snapshot about 10 seconds after execution; it is not an immediate unsolicited poll.
- `LoRa command status`: diagnostic text (Queued, Awaiting confirmation, Confirmed, Rejected, Unconfirmed, etc.). One command at a time; busy requests are rejected and logged. Retry only after the previous result. `Unconfirmed` is an uncertain outcome, not proof of failure; the next receipt reconciles the actual settings.
- `LoRa RSSI downlink` and `LoRa SNR downlink`: diagnostic sensors from authenticated receipts. Existing uplink diagnostics remain unchanged. The proxy never substitutes guessed values for confirmed settings.

The node persists accepted interval and power settings in NVS; physical radio power is set via native configure(). No frequency change is applied. Node availability timeout follows the confirmed interval (at least 420 s). The native 2026.11.3 SX126x TX operation is synchronous; warnings about a long loop operation can still occur, even though ACK waits and retries use millis-based scheduling. Continuous RX increases tracker current draw; low-power receive windows, asynchronous native TX, gateway discovery, coordinated migration, remote restart and OTA remain future phases. No remote restart command is exposed yet.

The rolling-hour budget estimates airtime for the fixed profile and charges all attempted packets including retries, receipts, and failed transmissions. The in-memory budget resets on restart; do not repeatedly restart to circumvent duty cycle. The budget limits this component only and is not a regulatory compliance guarantee. Verify on air before production.

## Qualification

- Compile both YAMLs in ESPHome 2026.11.3. Check gateway OTA and native API on 6053 before changing tracker.
- Old tracker: gateway should continue to receive legacy snapshots, no controls advertised yet.
- New tracker: first full snapshot, then ACK + receipt, subsequent compact frames (8 sensors => 39-byte plaintext, 73-byte encrypted radio packet). Confirm no re-registration on every compact update.
- Existing HA tracker should expose 12 numeric sensors (8 remote + four link metrics), two numbers, one button and one text sensor. Numbers must reflect confirmed receipt values. If missing, reload existing integration.
- Change power 10 to 8 dBm. Wait up to the configured interval plus retry window. Confirm `Queued` → `Awaiting confirmation` → `Confirmed`, then value 8. Restore 10 dBm.
- Change interval 180 to 120 s; wait for confirmation, observe timestamps of subsequent snapshots; restore 180 s. Reboot tracker by USB and confirm persistence. Check gateway timeout if testing 600 s.
- Test request snapshot button, check an extra snapshot after the queued command executes. Try a temporary radio outage without transmitting on a different profile; confirm bounded retries and recovery with a full descriptor. Restart gateway and verify descriptor recovery. Test mDNS and native API remain available.
- Save both logs with overlapping times, plus screenshots/values of the new controls. Do not promote the release until hardware qualification passes.

Host tests exercise codec, schema guard, duplicate/replay guard, fragment recovery, airtime budget, native protobuf fields, previous mDNS lifecycle and profiles. They do not execute the ESP32 radio, NVS, Noise or AES-GCM implementation.
