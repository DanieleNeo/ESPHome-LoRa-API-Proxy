# 0.8.0-alpha3 — OTA Transport & Dedicated Airtime Budget (host foundation)

## Implemented scope

A complete reference exchange of signed manifest, chunk data, selective status and final hash verification over real AES-GCM frames, in a host harness. `ota_transport.h` (sender/receiver and strict wire codec), `ota_secure_frame.h` (authenticated envelope) and `ota_airtime.h` (candidate durable manager). Production node/gateway OTA dispatch, physical radio scheduling, credential provisioning and inactive ESP32 partition adapter are NOT wired. No target firmware activation, no live YAML toggle. Existing gateway and node reject v5 frames in ordinary dispatch. The existing operational ledger remains in use; the candidate manager must replace it across all TX paths, never run in parallel with it. These are explicit remaining integration tasks, not qualified features.

## RF frame sizes

| Message | Payload bytes | RF bytes (18 header + 16 GCM tag) |
|---|---:|---:|
| Manifest part (96 bytes data, 2 parts) | 117 | 151 |
| Full chunk (128 bytes data) | 149 | 183 |
| Poll / Finish | 21 | 55 |
| Status | 30 | 64 |

Each carries a 16-byte prefix of SHA-256 of the signed canonical manifest body as a routing identity. The receiver checks the full signed manifest, full checkpoint digest and final image SHA-256; the prefix is not an authorization mechanism. A single-frame v5 envelope is separated from normal radio messages. The frame helper derives OTA-specific directional keys by HMAC-SHA256 from caller-provided directional association keys, binding both full MACs and boot epochs. It checks sender, boot, direction, tag and strictly increasing sequence. Lost/reordered frames are recovered by issuing new messages, not accepting old replayed ciphertext. Keys and epochs must come from an authenticated per-node association with durably allocated epochs; reconstructing a frame endpoint with identical key/epoch context is prohibited. Neither provisioning nor runtime session routing is implemented here.

## Selective transfer

Two manifest parts are reassembled and the signed manifest is authorized before storage opens. The sender reads only the needed chunk from its source and prepares at most one frame; repeated `next()` before `transmitted()` yields the same payload. Actual admission must happen only after ordinary queues, half-duplex availability and durable airtime reservation are checked; a blocked frame must not advance the transfer. Receiver status echoes the pending request ID and separates committed offset and current volatile bitmap. At most eight chunks between queries. Missing chunks are resent; already reported bits are not sent again. Timeout causes a fresh poll (or manifest resend before admission); after 16 consecutive stalled queries the sender stops. After reboot, use a fresh authenticated context and reopen the same manifest, reloading the durable offset. Never treat a completed bitmap as a persisted block. `Finish` verifies full image SHA-256, with no boot switch. A rejected or storage-failed transfer requires local recovery; explicit abort/reset remains open.

## Candidate shared airtime manager

EU qualified channel plan: separate durable rolling-hour ledgers for the 868.0–868.6 and 869.4–869.65 MHz bands, with validated nominal PHY edges. Example ceilings 36,000 ms and explicitly configured up to 360,000 ms; these are project policy parameters, not authorization to transmit. NORMAL OTA uses configured ordinary cap. FAST OTA restricted to the qualified 869525 kHz centre and explicit high-band cap. LABORATORY uses one global ledger; an explicitly permitted temporary override raises its ceiling to 3,600,000 ms for up to 30 minutes. No reset of debt. OTA reservation stops at 80% of the mode cap; ordinary TX can consume the remaining allowed airtime. Ordinary pending traffic blocks new OTA reservations. All directions must account independently on their respective physical transmitters. New ledger namespaces default to a full conservative rolling-window debt unless a trusted installer confirms a full idle window. Never reset namespaces or switch policy profiles to bypass outstanding debt; production migration must account conservatively for old ledger use. No automatic channel migration is provided. No timing guarantee or legal exemption follows from OTA.

## Analytical example (1 MiB, no loss, no compression)

8,192 data frames, 1,026 polls/finish including initial admission and final verification, 1,026 status replies, two manifest parts. At SF7/BW125/CR4/5/P8, gateway TX cost 2,603,758 ms (~43.4 minutes), node TX 132,354 ms (~2.21 minutes), as computed by the existing model (includes its guard). Equivalent gateway duty at 80% of a 1% cap: 90.41 hours; at 80% of a 10% cap: 9.04 hours. Excludes real scheduling, radio switching, flash latency, traffic and retries. This replaces the earlier optimistic 160-data-byte/frame feasibility estimate for this reference format.

## Validation and deployment gates

Run `python tests/run_ota_manifest.py` and `python tests/run_ota_manifest.py --sanitize`. The test uses signed fixtures, actual OpenSSL AES-GCM/HMAC behind the existing mbedTLS host stub and mocked NVS. Loss/tamper/replay, restart, strict codec and shared cap are tested. The Linux file-backed process crash tests from alpha2 remain. These do not simulate radio collisions, provision session keys, qualify target crypto or validate ESP32 flash. See cumulative hardware plan. Production integration before live OTA must also include safe queue/driver admission, real source/storage adapters, per-node credentials, persistent anti-rollback, local authorization, explicit abort/recovery and platform boot validation.
