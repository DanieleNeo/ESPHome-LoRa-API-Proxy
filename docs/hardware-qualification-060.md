# Cumulative hardware qualification — 0.6.0 / 0.7.0 / 0.8.0 development series

Last user-confirmed hardware baseline: 0.6.0-alpha8. Alpha9 through 0.8.0-alpha7b are local-development releases; do not mark as physical PASS before the later session. Install only the latest selected cumulative firmware, gateway first, then all nodes; mixed old/new firmware is not a supported deployment. Keep keys, NVS, radio policy, and previously working hardware pin mapping. Save baseline configuration and logs before upgrading. No need to install every intermediate alpha. Use a virtual actuator setup (no real motor/HVAC load) first.

| Milestone | Physical test | Acceptance | Status |
|---|---|---|---|
| alpha9 | Cover discovery | Native Cover entity, correct capabilities | Pending |
| alpha9 | Open/close/position/STOP | Local movement and final position; STOP cancels queued movement, no guarantee over RF | Pending |
| alpha9 | Tilt-capable cover | Correct tilt and supported stop/toggle capabilities | Pending, needs suitable test entity |
| alpha10 | Climate discovery | Native single and dual thermostat, modes and visual limits | Pending |
| alpha10 | Single setpoint + mode | HEAT and OFF, changed target, actual action follows virtual thermostat | Pending |
| alpha10 | Dual setpoint | Low/high reflected in HA, reversed range rejected | Pending |
| alpha10 | State changes | Temperature/action/local updates via delta, periodic complete state | Pending |
| alpha10 | Availability | Missing state then restored state; gateway/node restart and resync | Pending |
| alpha11 | Entity registry and native command mapping | Same entity IDs, metadata and states; each authorized command reaches its own entity, unauthorized entities stay hidden; check after reconnect | Pending |
| alpha11 | Resource and compatibility checks | ESPHome target build, flash/heap, optional domains, no mixed-version interoperability requirement | Pending |
| alpha12 | Compression and compact delta | `COMPRESS_TX/RX`, compare actual packet counts/airtime, verify raw fallback and changed delta marker, lost fragment/ACK recovery, rejoin | Pending |
| alpha12 | ESP32 resource use | Measure heap, stack high-water mark, flash size, compression latency and energy with 32 entities | Pending |
| alpha13 | Property state deltas | Mixed catalog, brightness-only, position-only, temperature-only changes; unchanged properties preserved, missing/restore, lost ACK and periodic full state | Pending |
| alpha13 | Sparse commands | Light ON/OFF, RGB and transition; Climate mode, single/dual and partial targets; capability checks and no duplicate execution | Pending |
| alpha13 | Wire/resource qualification | Verify modeled vs actual airtime and RAM/CPU/flash; upgrade both ends together (new delta/command markers) | Pending |
| alpha14 | Fan | Virtual fan on/off, speed, direction and oscillation; local speed and lost receipt recovery; unsupported capability rejected | Pending |
| alpha14 | Lock | Virtual lock lock/unlock/open, unknown state and local updates, PIN-required rejection; no real door hardware | Pending |
| alpha14 | Valve | Virtual open/close/position/STOP, operation updates, STOP cancels queued commands; no emergency-stop guarantee | Pending |
| alpha14 | Native API and resources | Target compile with and without new domains; verify native HA discovery, stale/unavailable behavior, RAM/flash and limits | Pending |
| alpha15 | Heap and CPU profiling | Capture free/minimum heap, largest free block, stack high-water mark, flash size, latency of fingerprint and decode on actual ESP32; compare alpha14 and alpha15 using the same build configuration | Pending |
| alpha15 | Eight peers × 32 entities | Interleave fragmented descriptors, lost/duplicate/out-of-order frames, state-only updates, reconnect and reboot; check memory pressure and no stale/mixed metadata | Pending |
| RC1 | Strict association and upgrade | Confirm `require_association: true`, reject unassociated frames, enroll all nodes, preserve epoch/key/NVS, verify correct PHY and stable virtual entity identities | Pending |
| RC1 | Recovery and endurance | Controlled link loss/outage, repeated node and gateway reboot, incomplete fragment cleanup, no duplicate execution, restore telemetry without user intervention; 24 h minimum physical soak | Pending |
| RC1 | Security and persistence | Test fault injection only on spare equipment with controlled keys; no published uncommitted state, no TX on failed airtime/epoch reservation, no replay after restart | Pending |
| 0.7.0-alpha1 | Native link survey | Verify new diagnostic buttons/report, five probes, correct directional RSSI/SNR against logs, fixed PHY, no extra TX after cancellation, budget denial without sent probe, retry counts; test two peers independently | Pending |
| 0.7.0-alpha1 | Coexistence | Normal telemetry and commands continue; interruption on migration/session loss/local monitor; compare power-fixed measurements and capture actual airtime | Pending |
| 0.7.0-alpha2 | Remote passive sweep | Build node with shared survey core and matching BUSY/DIO1; verify ten centres, RX-only acquisition, known signal and threshold, restored operational PHY, no scan on unsupported driver | Pending |
| 0.7.0-alpha2 | Sweep reliability | Lost report retry without reacquisition; busy rejection, local duty denial, restore fail-closed on spare hardware, slow PHY, two peers and ordinary telemetry after scan; measure blocking duration and ESP32 RAM | Pending |
| 0.7.0-alpha3 | RF aggregation | Two remote sources with different known RSSI/occupancy; verify equal-source weight, retry counted once, freshness expiry, offline/registered masks, clear on forget, no RF changes | Pending |
| 0.7.0-alpha3 | Local monitor and native report | Compatible complete 25 kHz grid imports local source; mismatched profile/incomplete grid excluded; verify same report across HA devices, restart clears history, profile timing differences and RAM/CPU | Pending |
| 0.7.0-alpha4 | Link quality evidence | Native report per peer, first/final confirmations and retry count, calibrated directional SNR comparisons, no invented missing data; verify expiry, rejoin and PHY changes; repeat after TX power change; no automatic RF adjustments | Pending |
| 0.7.0-alpha5 | RF trial recommendations | Verify missing and expired evidence, offline nodes, nominal scan coverage, local and per-node policy, unchanged PHY until manual authorization; separate frequency and SF trials with fresh fixed-power evidence and rollback; compare modeled and observed airtime | Pending |
| 0.7.0-alpha6 | Power-aware evidence | Use radio manager, compare configured and actual conducted power; reject unknown, mixed or stale power, incomplete/retried surveys; compare both directions and hold shared gateway change if any member is missing | Pending |
| 0.7.0-alpha6 | Temporary TX trial | Opt in on a noncritical node; 2 dB reduction, 180 s lease, no persistence, lost receipt, total RF outage, node/gateway restart, failed driver reconfiguration, cooldown and migration exclusion; measure rollback delay, actual current and airtime | Pending |
| 0.7.0-alpha7 | Multi-node traffic | Compare spacing enabled/disabled with synchronized startup and 2–8 physical nodes; log overlap, delivery, retries, airtime, telemetry age and command latency for fixed load/PHY; check STOP and ACK priority, survey coexistence, recovery and budget. No assumed collision gain. | Pending |
| 0.7.0-alpha8 | Coordinated candidate trials | Opt-in on noncritical test network; verify two first-attempt rounds per member on candidate, unchanged powers, measured margins, no persistence before acceptance, rejection on loss/weak signal/policy/budget; recover prior PHY on precommit failure, reconcile missing finalization after durable commit; measure latency and lease headroom at 2–8 nodes. | Pending |
| 0.7.0-RC1 | Migration failure boundaries | On spare test equipment: reject late VERIFY/FINALIZE, fail preference write, reboot before and after durable decision, verify all peers converge to the selected PHY; measure maximum eight-node phase/lease headroom under actual duty budget. | Pending |
| 0.7.0-RC1 | Security and OTA readiness | Preserve epoch/key storage; verify local association policies and document shared-key trust boundary. Individual credentials and signed firmware ingress are not yet implemented; no OTA activation. | Pending |
| Regression | Existing Light, Select, Number, Switch, Button, sensors/GNSS | Previous controls and telemetry still operate | Pending on cumulative firmware |
| Regression | PHY migration, reconnect and airtime | Reassociation, no bypass of policy or accidental duplicated command | Pending on cumulative firmware |

Capture gateway and node version, ESPHome version, compiled flash/RAM sizes, RF configuration, entity catalog count, command status, and timestamped logs from both devices. Record separately target compile, hardware operation and Home Assistant UI. Use `cover-test.example.yaml`, `climate-test.example.yaml` and `additional-actuators-test.example.yaml` as current fragments; assemble a single merged test YAML when the cumulative target is selected. Hardware tests should remain virtual for controls until safe local interlocks and device-specific procedures are independently verified.

Distribution note: the user has not downloaded alpha10 or subsequent patches; alpha9 installation/download status must be established at cumulative delivery. Keep alpha8 as the last confirmed hardware baseline. No intermediate user installation is required.

## 0.8.0-alpha1 — manifest foundation

- Pending: compile the ESP-IDF P-256 verification adapter with the exact ESPHome/IDF configuration and verify positive/negative vectors on a spare ESP32. No live OTA in this alpha.
- Before OTA enablement: individual RF roots and provisioning/revocation; durable release floor (no rollback on NVS reset), actual board/MAC and inactive slot capacity, signed full application verification, power-loss and boot rollback tests.
- Pending: qualify separate subband ledgers, control reserve, maintenance lease and laboratory-only override on shielded equipment; never reset accounting to obtain new airtime.

## 0.8.0-alpha2 — resumable receiver

- Pending actual inactive-slot binding and persistent atomic checkpoint adapter. Test power cuts before/during/after erase, write, and checkpoint commit on spare hardware; verify prior sectors untouched and the active image never written. Reopen with the same signed manifest and verify the full image after restart.
- Measure RAM, flash wear, write duration, watchdog and actuator latency. Never enable OTA without per-node credentials, target signature verification, trusted release floor and safe boot rollback.
- Verify future selective ACK distinguishes volatile received bits from durable offset, handles reboot and stale ACK, and respects control reserve and per-subband airtime.

## 0.8.0-alpha3 — reference transport and budget

- Host-only reference endpoints. Before any RF OTA, integrate production RX/TX, per-node session credentials, and use one ledger manager for ALL traffic (including status ACK and discovery) on each physical transmitter; verify conservative cold-start debt and no reset across policy/PHY changes.
- Test selective bitmap, stale queries, independent reboot, signed manifest mismatch, loss of a full burst and control queue precedence on shielded equipment. Confirm real timing, budget for each direction, ordinary traffic latency, and effective airtime.
- Qualify actual frequency/bandwidth, local RF policy, allowed power and applicable access conditions. Laboratory override only under explicitly permitted conditions. No production enablement, partition writing or boot selection in alpha3.

## 0.8.0-alpha4 — ESP32 flash staging adapter

- Host stub implementation exists; no target build or physical flash qualification yet. Compile with the exact ESPHome/ESP-IDF version and mbedTLS options; verify selected partition layout, boot/running guard, flash encryption alignment and real flash readback/streamed SHA-256.
- On a spare ESP32 only, inject real power interruptions during erase, data program, readback and NVS commit. Reboot with a fresh authenticated session and the same signed manifest; verify previous sectors, active firmware, boot selection, bound checkpoint and final hash. Test corrupt/stale records and changed slot; never automatically clear a conflicting checkpoint.
- Measure actual heap/stack, watchdog and automation/actuator latency during erase/program/hash. Establish exclusive ownership across all update methods and battery/power admission before runtime wiring; protect boot selection and confirm no concurrent Wi-Fi OTA can write the same partition.
- Mandatory remaining gates: per-node roots, durable trusted release floor, explicit abandon/recovery, runtime RX/TX scheduler and single ledger across all traffic, conservative airtime migration, platform boot validation and rollback. No live OTA YAML or activation in this increment.

## 0.8.0-alpha4b — shared runtime TX admission

- Qualify the common `lap_gw_air` / `lap_node_air` persisted ledger on target; check normal TX and internally armed test OTA share one counter, no credit after reset or retune, and NVS failure denies TX. Measure ordinary traffic latency under OTA admission. In a shielded/authorized setup only, verify explicit laboratory override expiry and retained debt. FAST remains disabled in live TX until independent-subband migration is implemented and qualified.
- Exercise one prepared frame slot under both driver backends, pending ordinary traffic, retune/session renewal, driver BUSY/failure and expiry, including asynchronous buffer lifetime. Confirm the production RX path remains closed until individual credential provisioning, exclusive update ownership, durable release floor, and explicit arming are available. No live firmware transfer or activation in alpha4b.

## 0.8.0-alpha5 — independent-sector firmware compression

- Compile bounded LZ4 decoder on ESP32; test actual signed application images, incompressible sectors, final partial sector, malformed length/offset/extension and torn storage writes. Verify memory headroom including a separate encoded-sector assembly buffer (up to 4 KiB) and scheduling latency. Verify original signed SHA-256 after reconstruction and restart at decoded offsets.
- Compare raw/DEFLATE/LZMA2/Zstandard on real firmware; do not infer RF throughput from synthetic data. Design authenticated compressed-fragment bitmap and codec admission; current OTA wire is still uncompressed. Maintain ordinary airtime reserve, exclusive ownership, per-node roots, durable release floor and activation gates.

## 0.8.0-alpha6 — differential update and LZMA

- Acquire pinned LZMA SDK sources and target-build the guarded decoder; validate fixed LZMA1 properties, exact input/output, EOS, malformed lengths and allocation cap against the same vectors. Measure actual memory, stack, CPU/watchdog, concurrent traffic, and use real firmware pairs to compare full and differential compression (4 KiB default; 8/16 KiB are benchmark-only).
- Verify exact running-image identity/length and read-only source adapter, reject wrong/changed base after reboot, full fallback, and source/target non-aliasing. On spare hardware test power loss during reconstruct/write/commit, unchanged active firmware, final signed target hash, and resume at decoded sector boundary. No activation before secure boot validation, ownership, individual keys, release floor and live authenticated compressed/delta framing. Existing OTA/airtime/FAST gates remain.


## 0.8.0-alpha7 — packed OTA orchestration
- Host qualified: strict package index, exact base identity, authenticated plan and record fragments, selective packed masks, durable decoded offset, fresh authenticated session on resume, full fallback after wrong base, driver-failure nonce regeneration. Test exact signed target; no live radio RX or activation.
- Hardware gates: build compact LZMA SDK and target adapter, verify exact immutable running image size/hash, exclusive ownership across native ESPHome OTA and LoRa OTA, per-node credentials and durable release floor. Exercise power cuts at sector write/commit, replay, malformed fragments, base mismatch and full fallback. Measure heap, stack, watchdog, flash write latency and RF latency.
- Integrate both runtime adapters with shared radio scheduler only after these gates. FAST stays disabled in deployed runtime until all ordinary and OTA TX paths use one safely migrated per-band ledger; preserve previous debt and explicit local policy, test reboot and mode transitions, no simultaneous transceivers implied. Test return to previous profile, command/telemetry availability and ordinary reserve. Verify legal access conditions before RF use. No boot selection until separately qualified.

## 0.8.0-alpha7b — runtime FAST and individual OTA roots
- Verify optional policy/codegen on actual ESPHome; qualify all ordinary and OTA TX on 869525 kHz, PHY edge checks, 20% OTA reserve, reboot debt and opt-out; use shielded or otherwise compliant test setup. The current aggregate-only ledger intentionally blocks low-band TX after excess high-band debt. Do not automatically switch back until independent per-band accounting is implemented and qualified.
- Validate provisioned distinct roots, wrong/absent root and MAC, old association replay, and retained sequence state over pauses. Never expose secret roots in diagnostics; evaluate physical at-rest protection and revocation. No actual OTA RX or firmware activation in this increment.
- Test sequential driver completion and failure, half-duplex contention, and command latency. SDK acquisition/target build, exclusive flash ownership, exact running-image identity, durable package storage/release floor, live sender/RX routing and boot rollback remain mandatory gates.


## 0.8.0-alpha7c — independent runtime ledger and authenticated RX routing
- On actual ESP32, verify atomic `airtime_v2` migration from previous nonzero aggregate debt, independent qualified EU bands, NVS corruption/failure, ambiguous lowering checkpoint, reboot without RTC credit, opt-out and mixed EU/lab mode, retention after TX driver failure. Measure RAM/flash endurance. Do not downgrade to the stale legacy key. In compliant/shielded conditions verify high-band FAST and low-band return while keeping the ordinary reserve.
- Compile both radio backends and validate locally armed RX route, individual key/association/PHY, no public arming, duplicate and altered frames, pause/resume, invalidation on migration, owner cleanup and shared session lifetime. Measure ordinary traffic latency. Full gateway package storage, operational sender manager, exclusive flash ownership across update writers, running-image identity, durable release floor and compact LZMA SDK must be completed before operational OTA. No boot selection in this increment.

## 0.8.0-alpha7d — file-backed bundles, running image and cooperative ownership

- Qualify gateway filesystem capacity, atomic replacement/power-loss semantics, descriptor lifetime and immutable file policy. Verify interrupted upload cannot replace the last valid bundle; authenticate and authorize the eventual upload service. Compare RAM usage with large packages; verify read failure stops sending.
- Establish exact installed image length and digest from trusted metadata; compare with offline firmware.bin, including ESP32 signing/padding and encrypted flash. Missing or incorrect identity must select full transfer. Confirm running partition never written.
- Wire one device-wide OtaOwnership into every flash/boot writer or explicitly disable incompatible native OTA services; verify competing requests, errors, pause, disconnect and reboot. The host arbiter is cooperative, not a global SDK lock.
- Compile target with actual ESP-IDF and compact LZMA SDK; verify watchdog/yield and memory headroom during hashing and decoder allocation. No boot activation in alpha7d. Durable release floor, activation/rollback and complete operational transfer still pending.

## 0.8.0-alpha8 — application-controlled boot validation and rollback

- Before enablement, install/verify rollback-enabled bootloader and confirmed previous OTA slot; verify ESPHome safe_mode, automatic IDF confirmation, shutdown, deep sleep and other OTA writers cannot bypass shared ownership or mark candidate valid. Keep activation inaccessible until gates pass. Wire trusted local health proof to individually authenticated fresh challenge response on current association, plus essential local checks; run manager promptly every boot, timeout/reboot on failure. No uptime-only confirmation.
- Verify exact signed inactive image and complete checkpoint before selection, rehash after boot, durable `lap_ota_boot/journal` intent and approved phase. On spare hardware cut power before/after journal writes, boot selection, pending boot, IDF confirmation, stage retirement and final journal. Verify old floor survives rollback, confirmed new floor and manifest survive reset, corrupt/missing metadata blocks activation, and a subsequent OTA can start. Test failure and ambiguous NVS writes. No eFuse changes. Verify running partition untouched and prior bootloader state recoverable.
- Test real RF loss, wrong node, stale association, no reply and watchdog before health; no automatic confirmation; verify actual rollback and rejoin. Measure hash time, heap, stack and scheduler availability. SDK LZMA, gateway upload/owner, identity exchange, boot manager wiring and public OTA still open. Host stubs do not qualify physical flash or bootloader.


## 0.8.0-alpha9 — local runtime and authenticated boot health

- Test both actual radio drivers with authorized local packed job, signed full/delta bundle, durable checkpoint, repeated pause/reopen on same association, delayed STATUS, PHY/session change, slot expiry, driver failures and normal command/telemetry priority. Verify the 250 ms interframe gap and 15 s reply timeout across supported PHYs, flash/write/hash timing and node duty-budget exhaustion; do not infer physical performance from the legacy simulator. Confirm local owner releases staging only after pending write/response lifetime is safe.
- Test real authenticated boot challenge/response using unpredictable boot entropy, exact release/length/full hash, individual keys, stale/altered/wrong-session requests, gateway readiness, health proof expiry, timeout and restart. Connect to promptly opened BootManager; no cached proof or deadline extension. Verify actual safe_mode/application-only confirmation, bootloader rollback and local health checks before activation. Do not expose public activation yet.
- Complete authenticated bounded gateway upload/atomic publication, persistent selected job and verified installed identity exchange; enforce device-wide exclusive OTA policy, target SDK/ESPHome build and real power cuts. Test exact paired firmware binaries for LZMA/delta savings and measure resource headroom. No mandatory YAML changes in alpha9.


## 0.8.0-alpha10 — supervisor and upload core

- Validate actual mounted gateway filesystem capacity, bounded stream ingress, authorization/TLS, timeout, temporary-file cleanup, fsync/rename durability and pinned source semantics. Power-cut during upload, publish and directory sync; reopen and revalidate after ambiguous result.
- On real NVS, verify 240-byte job journal, fresh and corrupt records, ambiguous commits, no automatic TX after reset, explicit policy/manifest reauthorization, node checkpoint resume, and failed/verified transfer. Cancel must not erase unrelated staging or activate any image.
- Supervisor is a local integration seam only. Continue mandatory target LZMA SDK, node arming, flash exclusivity, boot manager/safe_mode, activation and physical rollback gates; no target or radio hardware tests performed.

## 0.8.0-alpha11 — local device lifecycle and activation

- Verify locally authorized activation only on an idle associated node with exclusive staging released, exact signed image/checkpoint/partition hash; reboot callback exactly once, never on an ambiguous journal/selection. Test recovery of ARMED intent without automatic reboot.
- On candidate boot use a fresh unpredictable challenge; verify node health gate and independent live association, gateway STAGED authorization, same MAC rejoin and new key/replay state. Gateway authorization fixed at 240 s, candidate deadline 180 s; check actual timing at slow PHY and limited budget, including gateway reboot and expired authorization.
- Confirm rollback-enabled bootloader and explicit application-controlled confirmation; ensure `safe_mode`/other ESPHome OTA writers cannot independently confirm or mutate the staged partition. Verify deadline remains serviced when node transport fails or is busy. Test real reboot, power interruption, rollback and identity/checkpoint cleanup across two successive firmware updates.
- Host tests use radio/bootloader stubs; physical ESP32 build/SDK LZMA, network upload, actual device owner and safe activation still open. Keep runtime feature disabled by default until gates close.

## 0.8.0-alpha12 — OTA service and installed firmware reconciliation

- Exercise one authenticated upload connection, strict offsets, <=4 KiB fragments, 30 s idle/600 s lifetime, disconnect and authorization revocation. Keep fixed private paths; verify target VFS flush/rename/power-loss semantics, available storage, and no competing publisher during Pending/Running/Staged/Blocked. No LAN listener yet.
- Confirm STAGED is not treated as installed; on actual candidate confirmation verify signed installed identity from the boot journal, query/report over individual credentials, full signed manifest digest, fresh nonce, request, session, replay rejection and 120 s deadline. Wrong/old/absent report must leave STAGED; retry after new explicit authorization. Test NORMAL budget deferral and rejoin, reboot of gateway, ambiguous commit, CONFIRMED recovery and second update. Phase 4 uses the same 240-byte record; previous reader does not support it.
- Production remote activation, actual ESPHome authenticated ingress/boot owner, SDK LZMA compilation, safe_mode/flash writer exclusivity and physical rollback are still prerequisites. Do not enable until qualified.

## 0.8.0-alpha13 — authenticated remote activation

- Verify exact signed manifest handoff from staging to local trusted owner. Reject unarmed, wrong manifest, replay, altered packet, wrong direction and expired local permit; enforce no flash/restart action within RX callback. Confirm 60 s node permit, 30 s gateway send window and 5 s retry spacing across millis rollover and actual airtime deferrals. Test an in-flight packet at authorization cancellation and explain that already accepted requests cannot be recalled.
- Verify activation cannot rebind after association change, whereas only boot health may rebind the same MAC within 240 s. Verify current policy, staging lease release, exact checkpoint, signature, SHA-256, journal and boot selection before physical reboot. Test no restart on failed/ambiguous select. Test rollback without gateway and durable CONFIRMED reconciliation only after exact signed installed manifest report.
- Production startup owner, verified manifest handoff/persistence, target SDK LZMA, target VFS/network upload and `safe_mode`/flash writer exclusivity are outstanding. Actual target and physical tests mandatory before enabling. No YAML changes in this host increment.


## 0.8.0-alpha14 — autonomous device OTA manager

- Exercise actual startup composition with trusted signing key/board/MAC, fresh boot entropy, durable floor and explicit bounded receive lease (max seven days). No automatic arm on reboot, no remote lease creation, receive-only vs activation permission. Verify recovery after association change before completion and explicit reauthorization after expiration.
- Power-cut around the new 200-byte `lap_ota_stage/verified` receipt and first VERIFIED uplink. Failed or ambiguous persistence must not send VERIFIED or arm activation. Drop first VERIFIED and verify repeated FINISH still works; permit expiry must not rearm or interfere with final response while the receive lease remains valid. Check flash ownership release before deferred ACTIVATE, actual radio/flash readiness, no premature boot selection.
- Reopen receipt after reset; verify CRC, signature, exact checkpoint, durable floor, installed and candidate hash. No selection during check_staged. No stale receipt after confirmation. Corrupt/missing record and authorization expiry must not restart. Verify automatic report after confirmation and bounded reporting on startup/rejoin; gateway stays STAGED until reconciliation.
- Explicitly qualify bootloader rollback and ESPHome safe_mode exclusivity, other OTA writers, physical power cuts, SDK LZMA build, memory and watchdog, actual target VFS/network ingress and profile migrations before activation. Production OTA remains disabled; no mandatory YAML changes.

### 0.8.0-alpha15 — target composition (deferred physical gate)

- Verify real ESPHome / ESP-IDF build, MbedTlsCrypto and fixed LZMA decoder. Measure largest allocatable heap block, decoder peak, execution time, watchdog and fragmentation over repeated mixed compressed/delta sectors; compare SDK when available.
- Verify exactly one boot/flash owner; no safe_mode or other OTA confirmation/writer can bypass authenticated health. Provision floor once under trusted local control; missing journal fails closed. Confirm initial bootloader and two app slots support rollback. No automatic startup instance yet.
- Verify complete/unknown-base and known-base transfers, durable identity after confirmation, restart/rollback under power loss. Test local consent expiry, gateway upload and FAST migration once implemented. No physical qualification or deployment in this increment.

### 0.8.0-alpha16 — network ingress and FAST coordinator (deferred physical gate)

- Verify target TLS server and certificate trust/pinning/revocation, hostname verification, bounded RAM and nonblocking progress; fail closed on missing/incompatible TLS. No endpoint on target yet. Check target VFS fsync/rename guarantees, capacity, power loss around publication and old-file preservation. Test real PC uploader and 4 KiB boundaries with normal traffic. Do not expose start/activation through upload.
- Verify original PHY intent written before migration, return to exact original modulation, all registered members verified, high-band policy on every node, and separate duty budgets. Run full update and coordinated return with physical nodes, including offline member, expiry, policy revocation, gateway reset, lost commit/finalize, ambiguous NVS, and recovery after high-profile persistence. No forced local retune or automatic lease renewal.
- Integrate one serialized operational owner, real target startup, exclusive safe_mode/flash policy and physical rollback. No OTA deployment before target build and hardware qualification. No mandatory YAML changes.

### 0.8.0-alpha17-dev1 — partial deployment integration (not deployable)

- Validate real ESPHome config/codegen and both SDK rollback branches; ensure no competing confirmation/writer, bootloader rollback and two valid app slots, explicit initial floor provisioning, key rotation after epoch reset, essential-health probe. Power-cut and startup failure with PENDING_VERIFY must return to known-good image; exercise missing/corrupt NVS, failed catalog/radio, expired health, restart fallback.
- Bind the real target gateway TLS endpoint to one serialized owner; certify bounded worker handoff, partial read/write, disconnect, cert pin/revocation, resource admission, handshake and connection deadlines, normal traffic latency while hashing/writing. Qualify mount and storage durability under interrupted publication and power cuts. No implicit formatting.
- Verify FAST lease gating, cancellation during entry, expiration, return and reconciliation with physical nodes. Current increment tests host/stub paths only; no distribution or hardware release.

### 0.8.0-alpha17-dev2 — target storage and TLS candidate (not deployable)

- Choose a trusted gateway partition table with two nonoverlapping data banks (`lap_bundle_a`, `lap_bundle_b`, subtype 0x40), each at least the maximum full+delta bundle rounded up to 4 KiB. Preserve NVS, gateway app OTA slots and existing data. Verify actual flash size, partition subtype support, encryption/alignment, capacity and readback. Explicit local commissioning of the new selector only; lost NVS is not implicit authorization.
- Cut physical power during each erase/write/readback/validation and NVS commit window; verify selected old/new bundle and pinned reader exclusion. Test missing/corrupt selector, ambiguous commit, flash wear, full NVS, bad package, abort, interrupted upload. No blind bank fallback. Confirm actual reconstructed node SHA-256 independently.
- Compile candidate Mbed TLS server with actual ESP-IDF/ESPHome, TLS 1.3 ephemeral mTLS and retained peer cert, PSA initialization, trusted time and entropy, certificate pin/expiry/revocation, resource admission, handshake/idle/total timeouts, real client interop. Verify dedicated task priority, stack/heap and largest free block, bounded mailbox, no concurrent gateway access, malformed/partial frames, close races, lost FINISH reply and no unauthorized job. No network activation verbs.
- Measure worst-case flash erase/write/readback, signature/index validation and RF loop latency under continuous ordinary traffic. Move slow work off RF loop or prove scheduling margin; no assumption that nonblocking TLS implies nonblocking flash. Verify actual startup, safe shutdown, secure provisioning, rollback, hardware simulator and cumulative test plan before any production enabling. No partition or mandatory YAML changes in this increment.


### 0.8.0-alpha17-dev3 — gateway lifecycle / TLS worker (deferred physical gate)

- Verify real ESPHome final validation/codegen and actual ESP-IDF/Mbed TLS TLS 1.3 build with correct Kconfig; compare OTA-disabled and opt-in gateway startup, genuine credentials and wrong/expired certificates, target MAC and explicit IP binding. Verify native API port conflict and existing ordinary gateway operation when OTA setup fails.
- Check explicit initial bank commissioning and retry/repair versus missing/corrupt NVS; never initialize empty selector as automatic loss recovery. No automatic listener/job authorization on restart. Verify trusted local provisioning path, storage/handling of server private key, client pin rotation and secure clock/entropy checks. Verify node release floor independently.
- Measure actual FreeRTOS task stack high-water, internal heap/largest block before/during/after handshake and repeated sessions, scheduler/watchdog, and cooperative shutdown during handshake/upload. Grant expiry and loss of health must close endpoint; timeout/revocation cannot undo a previously committed FINISH. Verify heartbeat behavior during longest legal legacy TX and native async RX.
- Measure max OTA owner poll and RF service gap during sector erase/write/readback, FINISH index validation, NVS writes and ordinary traffic, including long legal airtime/discovery/FAST. Exercise sticky latency trip and explicit reset, measure physical cache suspension. The guard is diagnostic and blocks further ingress; does not isolate flash. Qualify a bounded slow-work strategy before production.
- Retain all prior storage power-cut, rollback, migration, airtime and full regression gates. No target build or physical PASS for dev3; distribution suspended.

### 0.8.0-alpha17-dev4 — operational integration (deferred physical gate)

- Verify local target selection across at least two individually enrolled nodes and exact recovered Pending/Staged target, with no cross-target upload or job activation, including restart to default YAML.
- Test explicit maintenance erase at RF idle, full/partial prepare, power cuts, pinned bank safety, ordinary command and incoming packet latency during actual erase/write/readback/FINISH/NVS. Measure watchdog, flash cache stalls and guard behavior. Preparation does not guarantee RF continuity.
- Qualify secure local credential transfer, DER parsing on actual Mbed TLS, caller buffer wiping, private key storage/rotation, memory admission, exact client pin and real TLS 1.3. No new remote authority or plaintext persistent storage.
- No actual ESP32 compilation or deployment in this increment; complete general/simulator/browser regressions and cumulative hardware gate before release.

### 0.8.0-alpha17-dev5 — target readiness (deferred physical gate)

- Validate actual generated partition table, flash size, both app slots and rollback policy, both bundle capacities, no overlap, actual SDK and maximum image/bundle sizes. Offline checker is not a target build.
- If TLS retained: qualify trusted commissioning/rotation of encrypted `lap_tls_keys`, independent digest, runtime flash encryption, secure boot/debug policy, read faults and no plaintext fallback. No automatic provisioning or eFuse changes. Measure synchronous credential read/hash latency and heap peak.
- Review existing Noise transport as alternative with separate credentials, authenticated endpoints, replay protection and bounded framing; preserve all signed firmware, radio, job and activation policies. No deployment until selected transport, full regressions and physical qualification pass.


### 0.8.0-alpha17-dev6 — Noise transport candidate (deployment suspended)

- For the selected Noise candidate replace TLS-specific PKI/clock/DER/PSA server gates in dev1–dev5 with actual Noise-C/Python cross-library interoperability, independent per-gateway PSK provisioning and rotation, entropy, wrong key/prologue, tamper, captured record replay across sessions, malformed/truncated frames, partial I/O, idle/lease expiry, memory admission, repeated connect/disconnect and no plaintext/TLS fallback. Existing native API must continue operating; verify thread safety of the linked Noise-C build and RNG. No physical or cryptographic PASS in dev6.
- Measure actual task stack, heap, largest block, watchdog, CPU/handshake latency and ordinary RX/TX service under concurrent native API and upload. Compare against previous baseline only with actual measurements. Keep all existing storage power-cut, flash latency, signed firmware, authorization, FAST, boot rollback and cumulative regression gates.
- Build real ESPHome gateway and node with selected SDK; verify partition layout and application-only image, real signed full/delta publication, separate job start/activation, final confirmed state. Check actual uploader from Device Builder runtime or CLI; no native Install button integration in dev6. Real Python Noise test blocked by unavailable dependency, not a PASS.


### 0.8.0-alpha17-dev7 — Noise qualification (deferred gate)

- Run `tests/test_ota_noise_client.py` with the actual Python dependency, then `tests/run_ota_noise_real.py --sanitize` with the actual ESPHome Noise-C fork native library and headers. Confirm successful signed publication and no job start; wrong PSK/prologue, malformed/tampered/replayed records (same and cross session), incomplete and invalid signed uploads must not replace the previous package. A timeout is a failed test, not a successful security rejection.
- Verify exact ESPHome/ESP-IDF compilation, linked fork configuration, entropy, concurrent native API, low-memory handshake termination, absolute deadlines, real radio scheduling and flash latency. Test actual target key commissioning and explicit rotation with no credential reuse. No YAML key embedding, automatic authorization, or eFuse changes.
- Preserve TLS historical references until real interoperability is established; no production fallback. Earlier physical flash/boot/RF/rollback gates remain. No release or installation before cumulative hardware qualification.

### 0.8.0-alpha17-dev8 — operational workflow / target integration (deferred gate)

- Run the isolated `tests/run_ota_target_build.py` in a real ESPHome environment with actual ESP-IDF. Both build-only YAML files have false health and disposable credentials; never flash them. Inspect real generated SDK configuration, linked Noise fork, app-only images and partition size. The opt-in node now rejects incompatible SDK rollback policy during compilation; qualify the actual installed bootloader and absence of other confirmation owners separately.
- Embedded upload PSK via `!secret` is explicit opt-in, not encrypted storage. Confirm native/virtual API and radio key separation, no automatic listener or job grant, trusted local authorization and rotation. For runtime-only provisioning, independently enforce native API key separation. Protect firmware/build artifacts and device access; do not change eFuses or enable flash encryption automatically. Validate real health conditions and trusted local triggers before deployment.
- Qualify actual signed application upload and end-to-end job/reconciliation; preserve separate upload, radio, FAST and activation authorizations. Device Builder Install and trusted operational remote authorization are not implemented. Run real Noise tests, full general/RF simulator/browser regression and prior physical flash/latency/rollback gates. No target build or real Noise PASS in dev8, no distribution.

### 0.8.0-alpha17-dev9 — native OTA controls (deferred target gate)

- Compile and validate the opt-in `lora_ota_controls` fixture with actual ESPHome and ESP-IDF; verify select/button/text sensor registration only on encrypted native API. Test HA reconnect, repeated clicks, stale select and changing membership, separate actual selected MAC and durable job target. No optimistic state or automatic operations on boot/reconnect. Validate local physical consent input and deny all grant actions with consent/health false. No provision/reset or key rotation through HA. Measure prepare/flash latency, memory/watchdog and RF traffic during actions.
- Verify full and delta workflow with exact last confirmed base and stale/unknown base, explicit cancel/full recovery; no cross-target history. Exercise upload open/close race, partial session, pause/resume, FAST ready/expiry/return, node offline and recovered job; activation only from normal profile. Revoke physical consent while transfer/activation/query active and verify all volatile permissions stop without undoing already completed physical operations or fabricating a journal state. Confirm only from authenticated installed proof; distinguish staged bytes and actual running release in HA. Independently qualify node receive and activation consent and real bootloader rollback.
- No physical or native API qualification in this increment; retain distribution hold and historical TLS fixtures until real Noise and target build qualification. No mandatory YAML changes.

### 0.8.0-alpha17-dev10 — OTA dashboard (deferred physical gate)

- Verify optional embedded panel and standalone Lovelace card with actual native encrypted API entity IDs, device permissions, multiple clients, disconnect/reconnect, stale independent diagnostics, mode/FAST state and matching job MAC/release. Ensure no automatic commands, no optimistic installed state, explicit cancel/activation confirmation, safety-stop access and truthful gateway refusal messages. Verify local consent is independent and neither the card nor HA grants node-local receive/activation permission. Exercise full and delta jobs, pause/resume, FAST return, STAGED/CONFIRMED and rollback without treating a service acknowledgement as success.
- Browser tests with simulated HA, native host adapter and target seam syntax are not a physical test. Verify real Noise Python/Noise-C before removing inactive TLS reference, build with actual ESPHome/ESP-IDF, then perform cumulative physical RF, flash latency/power-cut, bootloader rollback, heap/watchdog and recovery qualification. Do not promote or deploy before these gates. No additional feature development is required solely to repeat blocked tests.


### dev10-fix1 — qualification follow-up

Ordinary local/remote component-list regression fixed. Host general suite covered in two executions (first timeout, remaining tests passed), both RF simulator backends passed, storage, supervisor, browser and optional seam checks passed. Actual Noise, target build and physical gates remain open. See [qualification follow-up](ota-qualification-dev10-fix1.md). No deployment.


### 0.8.0-alpha17 — final consolidation candidate

- Operator FIX4 gateway and node target builds and real Python Noise loopback passed. Actual pinned native Python/Noise-C TCP interoperability passed, including ASan/UBSan; repeated successfully after removal of inactive TLS transport and certificate tooling. Historical TLS-specific qualification items are superseded; no need to provision `lap_tls_keys` or certificates for OTA upload.
- Rebuild the clean alpha17 candidate with actual ESPHome 2026.11.3 and ESP-IDF 5.5.6 before promotion. The prior successful FIX4 target build is not a build of this exact cleaned snapshot.
- Maintain physical qualification hold: actual Noise runtime/task/entropy, free heap and contiguous internal RAM, flash delays and RF/watchdog, HA entities and consent, normal/full/delta/FAST OTA, resume, power interruptions, authenticated installation report and rollback. Use actual flash/partition capacities, not assumptions from fixtures. No hardware flashed.
