# 0.4.2 — Transport consolidation

## Upgrade and qualification

Use the tested 0.4.1 deployment as the rollback baseline. The wire format, keys, node identity, radio profile, entity IDs and YAML schemas are unchanged. Upgrade the gateway by its normal Wi-Fi OTA path first, then the node by USB. Preserve NVS. A 0.4.1 peer can communicate with 0.4.2 during the transition; the persistence protections apply on the endpoint that has been updated. Keep the existing custom radio policy and Wi-Fi/OTA settings.

**ESPHome 2026.11.3:** supported legacy backend path, using the existing synchronous `transmit_packet()` API. The new scheduler still uses a common admission/completion contract, but the air time continues to block the loop. Warnings about long component operations may still appear.

**ESPHome 2026.12 native driver:** the development driver adds `start_transmit_async()` and a completion listener. The wrapper selects this path when the new `sx126x_radio.h` header is available. The packet callback accepts both the legacy vector and the newer borrowed ByteView. This is a compatibility candidate based on the upstream developer API, not a fully qualified firmware build. Do not update a remote production gateway to a prerelease solely to enable async. See https://developers.esphome.io/architecture/components/sx126x/ for upstream semantics and breaking changes. SPI setup and short driver waits remain synchronous; the airtime itself no longer blocks the ESPHome loop.

## Transport changes

- One TX slot per endpoint. The ACK timer and retry delay start at completion of the relevant transmission; no second transmission while the slot is occupied. Legacy synchronous calls synthesize a completion immediately on return.
- Driver BUSY admission defers the pending frame, with no attempt increment. A conservative airtime reservation is retained if a send is rejected after reservation. A failed completion still follows the bounded ACK/command retry path; never report success solely from the TX result. Command and telemetry receipt caches remain independent.
- Native busy/receiving checks reduce avoidable interference; retry jitter (0–250 ms, derived from sender identity and sequence) reduces repeated collisions. This is not a full MAC scheduler or guaranteed collision avoidance. A half-duplex receiver can still miss a transmission.
- A timed-out incomplete fragment assembly can accept a fresh retransmission of the same authenticated sequence. Completed messages cannot be reapplied.
- Local radio configuration is rejected when the new driver reports active TX/RX. The upstream configure API does not provide direct RF output measurement; physical power remains to be verified on hardware.

## Durable safeguards

### Airtime

`DurableAirtimeBudget` wraps the existing fixed-PHY rolling-hour budget. Before a TX, it commits a ceiling in NVS (rounded up in 1,000 ms blocks, clipped to the configured duty limit). Each TX consumes actual estimated airtime plus guard margin. The rolling window uses one-minute buckets and a one-second expiry guard. Downward checkpoints are coalesced to reduce writes. The gateway uses namespace `lap_gw_air`, the node `lap_node_air`, key `airtime`.

At boot the last persisted ceiling is charged as airtime debt from the new boot time. Without a trusted wall clock, time powered off is not credited. This can temporarily reduce usable airtime or defer commands for up to about one hour; another reboot does not bypass the debt. An old checkpoint can be conservative even after a long idle period. NVS read/write failure prevents TX admission where the ledger cannot establish a safe reservation. Do not erase NVS to recover airtime. The first update from 0.4.1 cannot recover the old RAM-only ledger; account for previous airtime before intensive testing.

### Replay

The gateway commits the authenticated MAC, boot epoch and sequence of each fully decoded, validated snapshot in NVS (`lap_rx_guard/snapshot`) before publishing its state. Older or equal snapshots cannot recreate stale state after a gateway reboot. Duplicate fragments in the same live session may still receive the cached authenticated ACK. A new gateway boot may initially reject compact frames without a descriptor; the node recovers with a newer full snapshot after ACK timeouts. Its normal interval still affects the time until first contact. The watermark does not persist the descriptor or API cache. Commands are still bound to the node boot epoch and gateway epoch as in 0.4.1.

The first enrolled MAC remains bound across gateway reboots. This is a single-node release, not a multi-node enrollment system. Replacing the tracker will require an explicit reprovisioning procedure; do not casually clear the epoch counters or replay state. Reusing the same key after resetting nonce epochs is unsafe. The watermark is written per accepted snapshot (480 writes/day at 180 s, 1440 at 60 s); NVS wear leveling is not an unlimited endurance guarantee. A durable per-session challenge/checkpoint design should be investigated before short-interval high-volume or multi-node deployment. This release does not claim replay protection for frames from before the first durable enrollment.

## Tests

Host regression: `python tests/run_host_tests.py`, `python tests/check_distribution.py`, `python tests/test_policy.py`.

Transport: `python tests/run_transport_sim.py` builds the real protocol classes against two mock native driver APIs and OpenSSL. It verifies immediate commands, BUSY admission and TX completion failure (async branch), lost receipts, single execution, bounds, ping, recovery and durable NVS safeguards. The simulator does not model all RF collisions, power loss during flash writes, real ESP-IDF NVS timing, full Noise TCP/mDNS, or actual driver behavior. `tests/host-results.txt` records the performed host checks.

Hardware acceptance:
1. Confirm both endpoints boot and print `TX backend: legacy synchronous` or `TX backend: native async` as expected.
2. Verify gateway OTA, API, mDNS, telemetry and immediate Ping/Power commands between normal snapshots.
3. Compare `LoRa command latency` with 0.4.1; verify persisted TX power and interval on node restart.
4. Restart gateway without resetting NVS. Wait for the next new descriptor and reconnection; old snapshots must not restore stale state. Check airtime debt behavior using normal traffic, without deliberately exceeding authorized duty cycle.
5. On a locally accessible test device using the newer native driver, verify callbacks, timeout recovery, RX/TX overlap and reduced component blocking warnings before remote rollout.

Discovery, enrollment, multi-node routing, profile migration, persistent descriptor cache, automatic entity export and LoRa OTA remain future phases. No new YAML properties or Home Assistant entities are required for this release.
