# Unanimous channel migration — 0.5.1-rc3

## Scope and upgrade

This version uses the same transaction protocol for one or multiple enrolled nodes, up to the provisional eight-slot limit. Update the gateway then all nodes; no YAML, pins, secrets or NVS erase is required. If the currently installed rendezvous network is on a non-bootstrap channel and nodes are still on older firmware, first return to bootstrap using the old release or update those nodes promptly. Older nodes can send basic telemetry and use ordinary commands, but cannot take part in new migration or decode an off-bootstrap handoff. No automatic downgrade is permitted.

## Transaction and invariants

| Phase | Physical channel | Admission / completion condition |
| --- | --- | --- |
| PREPARE | Previous | Freeze all persistent MAC slots. Require each to be associated and reachable, with no pending join or command. Send tokenized proposal to each peer. Each validates its local channel allowlist. No radio retune. |
| COMMIT | Previous | Only after all READY receipts. Send directed COMMIT to each prepared peer. A peer schedules retune after successful local receipt transmission. Gateway waits for all authenticated commit receipts and a guard period, then retunes. |
| VERIFY | Candidate | Send each peer an authenticated directed probe with the same token; each replies on the candidate. Normal node telemetry is suppressed during the trial. |
| Durable decision | Candidate | Only after every VERIFY receipt, commit the selected channel to `lap_channel/preferred`. If this save fails, recover the previous channel. |
| FINALIZE | Candidate | Send each peer the matching finalize operation, allowing it to resume telemetry. All receipts yield the fully verified status; missing receipts lead to reconciliation on the durable new channel. |

A single outstanding directed phase command is used at a time; retries reuse the existing encrypted command. A frozen bit mask records members and acknowledgements, with up to 30 seconds per phase and a shorter existing per-command retry limit. The prepared lease is 90 seconds; the committed local trial lease is 120 seconds. Gateway holds a receive guard even in one-node transactions; the node waits 500 ms after its commit receipt, and the gateway waits at least 800 ms after the last received commit receipt before moving. These are conservative candidate timings, not guaranteed target timing. After FINALIZE nodes stagger their full descriptors. Normal ACKs do not satisfy group verification. An explicit selection while a migration is active is rejected.

## Failure/reboot semantics

Missing/rejected READY aborts without retuning. If COMMIT or VERIFY fails before the durable decision, the gateway retunes to the prior operating channel, invalidates the affected sessions and waits for fresh association. A peer that has already moved may stay in its trial until its lease expires; if no VERIFY arrives it attempts one RX reconfiguration. A partial commit cannot be made perfectly atomic over a lossy half-duplex link. Do not equate local TX completion with reception. If every VERIFY succeeds and NVS commits the new channel, failure during FINALIZE does **not** roll the network back: mark unconfirmed peers unavailable and recover them by rediscovery. On boot the gateway tunes to its durable selected channel; nodes boot into discovery. No in-progress transaction needs to be restored to make the prior/new decision. This makes the selected channel durable, not every intermediate phase or membership progress. Power loss during any unconfirmed step can cause temporary unavailability until discovery succeeds. The software does not guarantee a maximum reconnection time under interference, collisions or exhausted airtime.

## Discovery

RENDEZVOUS (default) listens on bootstrap in opportunistic windows. The authenticated offer may include the current operating channel. Only the joining client moves to that channel after the confirmation; the gateway returns from its discovery window without changing the existing network. One handshake is served at a time in a window. Discovery backoff and gateway window spacing include deterministic jitter to reduce periodic aliasing. Missing registered members trigger somewhat longer (4 s) and more frequent windows; normal windows are 2.5 s. A user selection can close an otherwise idle discovery window before PREPARE. SCAN has no windows: nodes search the allowed finite channel plan while the gateway remains on the durable operating channel. The two modes are mutually exclusive. Fixed SF7/BW125/CR4/5/P8 and the conservative single airtime budget remain unchanged.

## Membership administration

The gateway exposes `LoRa registered members` (1-based slots, MAC and availability), `LoRa member to forget` (None or Slot 1–8), `LoRa forget offline member` (explicit action), and `LoRa membership action` (result). Selecting a member captures its MAC, and the confirmation checks that the same MAC is still in that slot. Removal requires the selected node to be offline, no migration/active join, and idle radio. It leaves a durable tombstone and frees the slot; other members keep their TCP ports. Slot 1 in UI maps to internal index 0 / TCP 6054. A removed device still possessing the shared network key can enroll again with a fresh authenticated join; this is administrative removal, **not** access revocation or a blacklist. Power off or otherwise decommission the device before removal. A new node occupying a freed slot has its own MAC and should appear as a new virtual HA integration. Old HA entries may need manual removal.

## Qualification

Host C++ simulation uses a deterministic frequency-selective medium, mocked NVS and SX126x synchronous/asynchronous driver paths, OpenSSL AES-GCM/HMAC. It is not a target ESP-IDF build, Noise/mDNS end-to-end test, or realistic RF collision model. See `tests/host-results.txt` for executed results. Compile gateway and tracker on ESPHome and test migration on working 868.x MHz channels first. For hardware multi-node integration, enroll multiple devices with unique names/MACs, test individual commands, normal channel change, powered-off member veto, missing confirmations and explicit removal. The 869.525 MHz downlink problem remains unresolved. Full PHY migration, per-subband airtime, fast reboot announcements, site survey and OTA remain subsequent milestones.
