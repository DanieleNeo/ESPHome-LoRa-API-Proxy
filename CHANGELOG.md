# 0.8.0-alpha17 — consolidation (qualification candidate)

- FIX4 target compilation succeeded for both gateway and radio-only node with ESPHome 2026.11.3 / ESP-IDF 5.5.6; real Python/Python and native ESPHome Noise-C interoperability qualified, including ASan/UBSan.
- Remove inactive OTA TLS target adapters, DER certificate credential storage, certificate generation/pack tooling and historical TLS-only test fixtures. Keep Mbed TLS signing, AES-GCM, HMAC, native ESPHome encrypted API and dedicated Noise PSK transport. No mandatory YAML, radio/bundle/NVS protocol changes.
- Real native interoperability now exercises the actual CLI, rejects oversized application frames and forbidden opcodes, preserves published bundle and does not start a job. Keep pinned offline dependency runner and corrected PowerShell collector.
- Final target rebuild and physical qualification are still required. Historical development notes and evidence remain available. No deployment.

# 0.8.0-alpha17-dev10-fix4 — manifest ECP dependency (candidate)

- FIX3 gateway built successfully with ESPHome 2026.11.3 / ESP-IDF 5.5.6 (943115 image bytes, 134555 static RAM bytes). Radio-only node failed at linking eight ECP/ECDSA functions. Declare the ESPHome `require_mbedtls_ecp()` dependency in both opt-in OTA codegen paths; no TLS role requested and no change to signature verification. Add optional `--target` to the compile-only runner to retry a single fixture. Target rebuild and actual Noise tests remain required.

# 0.8.0-alpha17-dev10-fix3 — optional network header isolation (candidate)

- ESPHome 2026.11.3 / ESP-IDF 5.5.6 target build reached generated `main.cpp` (997/1007) after FIX2; the generated `esphome.h` includes the inactive historical TLS adapter, triggering its intentional SDK compatibility gate and an unavailable TLS 1.3 API. Guard historical TLS target adapters and protected TLS credential partition adapter with explicit `LAP_LEGACY_TLS_ADAPTER_TEST` (never set by production codegen). Preserve their original strict checks when explicitly opted in. Do not enable TLS or change Mbed TLS SDK options.
- Gate Noise target server and FreeRTOS worker on `USE_LAP_OTA_GATEWAY`; retain `LAP_NOISE_REAL_HOST_TEST` for the native server interoperability harness. Prevent aggregate header inclusion from introducing the Noise dependency into radio-only node builds. No changes to the active Noise implementation, radio protocol, storage or mandatory YAML.
- New host aggregate-header isolation regression; gateway/node declaration-stub syntax and rollback/distribution checks pass. Actual target rebuild and cryptographic Noise interoperability remain required. No deployment.

# 0.8.0-alpha17-dev10-fix2 — Xtensa integer portability (candidate)

- Fix mixed unsigned int/uint32_t template deduction in traffic scheduling on ESP32-S3 GCC 14.2.0. Explicit uint32_t bounds, unchanged scheduling and protocol. Match types in the existing traffic regression. First actual ESPHome 2026.11.3 / ESP-IDF 5.5.6 build reported these two errors; both YAML configurations validated. Target rebuild still required.

# 0.8.0-alpha17-dev10-fix1 — qualification correction (candidate)

- Restore identical ordinary remote/local gateway component lists. Move the optional `lora_ota_controls` external source into the build-only gateway qualification fixture, with explicit static assertions. No runtime source, protocol, storage format or mandatory configuration changes. This is a qualification correction, not a feature increment. Real Noise/ESPHome and physical gates remain open.

# 0.8.0-alpha17-dev10 — OTA Dashboard & Final Consolidation (candidate)

- Optional collapsible OTA panel in `lora-spectrum-card.js`, also available as `custom:lora-ota-card`. Explicit entity mappings; no custom API, upload transport or new OTA authority. Stable DOM and native service requests, no optimistic outcome. Shows job MAC/release, selected MAC, requested mode, FAST state, listener, stored bytes, committed/verified progress and last request; historical CONFIRMED distinct from current proof of running firmware.
- Gateway job diagnostic reports persisted NORMAL/FAST/LAB mode; UI gates FAST start on Ready, normal start on Idle. Older diagnostics without mode remain supported with server-side validation. Explicit confirmation for activation/cancel; revoke confirmation on changed state. Stops available with unavailable diagnostics if their entities are available; server is authoritative for consent/health/authorization.
- Real Chromium regressions for both OTA and legacy spectrum/site survey with simulated HA; native adapter ASan/UBSan, A/B storage and supervisor/FAST regressions, and target seam syntax. No mandatory YAML, protocol, bundle or NVS changes. Noise real interoperability, ESPHome builds and hardware qualification remain open; historical inactive TLS reference retained. See [OTA dashboard](docs/ota-dashboard-080-alpha17-dev10.md).

# 0.8.0-alpha17-dev9 — Operational Controls & Consolidation (candidate)

- Optional `lora_ota_controls`: native encrypted API select, explicit upload/prepare NORMAL/FAST (full/delta)/migration/start/resume/pause/return/cancel/activate/reconcile buttons, diagnostic status and honest request result. Required maintained local consent, current health checks, bounded configured leases; no automatic grants. Loss of consent revokes control-issued volatile permissions and requests coordinated return. No commissioning, credential changes or node-local authorization via HA.
- Configured target policies bound to enrolled MACs, runtime route lookup; historical confirmed base hint for the same node/board, actual base verified on device. Distinguish STAGED from authenticated CONFIRMED. Candidate source integration, host adapter/supervisor/storage tests and C++ stub syntax only; actual Noise libraries, target compilation and HA hardware test remain unavailable. No mandatory YAML, radio/bundle/NVS format changes or deployment. Historical TLS fixtures inactive. See [operational controls](docs/ota-operational-controls-080-alpha17-dev9.md).

# 0.8.0-alpha17-dev8 — Operational Workflow & Target Integration (candidate)

- Optional `ota_deployment.embedded_upload_key` via ESPHome secrets; distinct from native/virtual API and shared/individual radio keys. Explicit local `start_configured_ota_upload` required, no boot listener or job grant. Runtime provisioning remains available. Embedded secrets are not protected at rest by `!secret`.
- Build-only local gateway/node configurations, resolved example partition layouts, disposable credentials and isolated `config`/`compile` runner. No flash or network device access by runner.
- Application-controlled SDK rollback becomes a compile gate for the opt-in node, shared with the existing runtime check. Test both old/new SDK macro spellings, reject startup confirmation and hardware anti-rollback. Correct stale runtime version labels.
- No new mandatory YAML, RF/bundle/NVS format changes, no deployment. No real Noise or target build qualification in this environment. Historical TLS fixtures remain inactive. See [operational workflow](docs/ota-workflow-080-alpha17-dev8.md).

# 0.8.0-alpha17-dev7 — Noise Qualification & Operational Simplification (candidate)

- Dedicated upload PSK generator with exclusive file creation and POSIX restrictive permissions; no automatic provisioning or key embedding.
- Strict one-byte application reply per authenticated record, absolute host handshake/session deadlines, close incomplete handshake when target memory admission fails.
- Real host interop harness using the actual gateway responder, ESPHome Noise-C fork, Python production client and signed POSIX publication; negative tests and no-job assertion. Real-library execution blocked by unavailable dependencies; declaration-only syntax and targeted regressions pass.
- Keep historical TLS references until real Noise qualification; no active TLS fallback. No radio, bundle or NVS format change, no mandatory YAML, no deployment.

# 0.8.0-alpha17-dev6 — Noise Transport & TLS Simplification (candidate)

- Switch the optional gateway upload task from TLS to dedicated Noise-C NNpsk0, per-gateway independent PSK, bounded records, no fallback. Remove active certificate startup methods; retain historic TLS fixtures pending real interop qualification.
- Python Noise uploader and one-command signed bundle preparation, including offline prepare-only; separate local activation remains unchanged.
- Host framing/lifecycle/regression and declaration-only target syntax tests; actual Noise dependency unavailable, real cryptographic interop and ESP32 build not qualified. No new mandatory YAML, radio or bundle format changes. See [Noise transport](docs/ota-noise-080-alpha17-dev6.md).

# 0.8.0-alpha17-dev5 — Secure Provisioning & Target Readiness (partial development increment)

- Optional read-only protected credential loader, independent expected digest and fail-closed encryption checks. No on-device provisioning writer or eFuse changes.
- Offline partition layout preflight; target build and physical qualification still pending.
- Preserve TLS pending transport decision; investigate reuse of existing Noise implementation. No mandatory YAML or RF format changes. See [target readiness](docs/ota-target-readiness-080-alpha17-dev5.md).

# 0.8.0-alpha17-dev4 — Operational Integration & Flash Latency (partial development increment)

- Trusted local dynamic target selection, individually enrolled MAC and current signed journal authorization on recovery.
- Optional one-sector advance erase of inactive bundle bank, serialized RF-idle maintenance gate and latency guard; no hard real-time claim.
- DER credential container generation and bounded trusted local RAM input seam; no device credential transport or persistent secrets.
- No mandatory YAML, radio/bundle/NVS format changes or deployment. See [operational integration](docs/ota-operational-080-alpha17-dev4.md).

# 0.8.0-alpha17-dev3 — Gateway Lifecycle & Task Integration (partial development increment)

- Opt-in ESPHome gateway owner attachment and explicit local commissioning/recovery; no listener or job authorization at boot. Single configured OTA target with individual radio credential.
- Bounded TLS worker lifecycle and candidate FreeRTOS adapter, explicit runtime key/certificate input, local health heartbeat, memory admission, cooperative shutdown and volatile lease revocation. Host thread tests with ASan/UBSan; actual SDK not compiled.
- Local certificate generation tool (separate TLS trust domain, IP SAN, exact pin); no on-device provisioning transport or persistent TLS credentials. Owner poll latency tripwire, not nonblocking flash.
- No mandatory YAML, RF/codec/NVS layout changes; no production deployment. See [gateway lifecycle](docs/ota-gateway-lifecycle-080-alpha17-dev3.md).

# 0.8.0-alpha17-dev2 — Target TLS & Persistent Storage (partial development increment)

- Replace the proposed target VFS with alternating dedicated raw flash banks, 4 KiB sector buffer/readback, CRC-protected NVS selector and explicit commissioning. Pinned old sources prevent bank reuse. Ambiguous publication blocks until explicit reread.
- Demand-driven bounded worker mailbox with actual host mutual TLS loopback across two threads. ESP32 Mbed TLS 3.6/TLS 1.3 server candidate and explicit banked gateway composition; no automatic listener/task startup or certificate provisioning.
- No mandatory YAML changes, RF protocol or codec changes. New optional selector `lap_ota_bundle/selected`; two dedicated data partitions required only for future target OTA use. No real ESP32 build or physical qualification. Flash writes/validation remain synchronous in the owner loop. See [target TLS and storage](docs/ota-target-storage-080-alpha17-dev2.md).

# 0.8.0-alpha17-dev1 — ESPHome Deployment Integration (partial development increment)

- Bounded nonblocking upload-session framing, real mutual TLS host reference, serialized gateway owner with explicit FAST gates and gateway loop seam.
- Opt-in node owner setup, local commissioning/receive/recovery, exclusive boot policy checks, domain-separated boot challenge on durable epoch, and pending-image fail-closed restart guard.
- No new mandatory YAML, wire format, compression, or NVS record layout. Target TLS endpoint and durable VFS are not integrated. No real ESP32 build or physical qualification. See [deployment integration](docs/ota-deployment-080-alpha17-dev1.md).

# 0.8.0-alpha16 — Authenticated Network Upload & Coordinated FAST Migration (host increment)

- Bounded authenticated upload ingress, TLS 1.3 Python uploader and mutually authenticated host TCP reference. No LAN listener or network activation on ESPHome.
- Durable FAST return intent, preflight policy check, coordinated return with bounded retries and explicit reset recovery; manual profile migration blocked while an OTA route is active.
- Preserve authenticated OTA route over temporary discovery windows; no OTA RX/TX on rendezvous PHY. Actual association/operating profile changes still invalidate the route.
- Fixed LZMA/delta and independent airtime accounting unchanged; no mandatory YAML or RF frame changes. New NVS journal `lap_ota_fast/intent`. Target build, startup, writer exclusivity and physical qualification remain gates.
- See [network upload and FAST](docs/ota-network-fast-080-alpha16.md).

# 0.8.0-alpha15 — Fixed LZMA & ESP32 Target Composition (host increment)

- Independent fixed-parameter raw LZMA1 decoder with 15,048-byte bounded probability workspace on host; output doubles as dictionary. Interoperability and malformed-input tests using independent liblzma, ASan/UBSan, and packed radio simulation using the fixed decoder. No format change.
- Concrete ESP32 owner composition joins boot backend, flash storage, running-image reader, NVS receipt, ownership arbiter and device manager. Explicit trusted local provisioning/attach/receive authorization; no default activation. A confirmed installed manifest is independently matched to running bytes before delta is offered.
- Actual ESPHome/ESP-IDF compilation unavailable; official SDK retrieval failed. No automatic startup, safe_mode/writer exclusivity claim, remote upload or physical activation. See [target integration](docs/ota-target-080-alpha15.md).

# 0.8.0-alpha14 — Autonomous Device OTA Manager (host increment)

- Local device manager owns the authorized receive/activation lifecycle; exact signed manifest is obtained from the verified staging endpoint and persisted before VERIFIED (new 200-byte NVS receipt).
- Same-route FINISH retry and ACTIVATE; expiry never renews authorization. Explicit receipt recovery rechecks candidate, installed identity, checkpoint and floor, then the existing boot manager revalidates at activation.
- Automatic boot-health polling and bounded installed report after confirmation. No new wire operation or codec; no mandatory YAML. Production startup owner, target SDK/rollback/writer exclusivity and LAN ingress still open.
- See [device manager](docs/ota-device-manager-080-alpha14.md).

# 0.8.0-alpha13 — Authenticated Remote Activation (host increment)

- Individually authenticated ACTIVATE message bound to exact signed-manifest identity and initial association. Explicit STAGED supervisor authorization, bounded retry and local node one-shot permit, deferred execution outside RX; no durable completion inferred from activation.
- Both real C++ scheduler simulations exercise unarmed and wrong-manifest rejection, authorized simulated reboot, re-association, boot health and durable installed identity reconciliation.
- Existing LZMA/delta and airtime policy retained. Target owner, manifest handoff, upload endpoint, compact SDK and exclusive safe_mode/flash policy still open. No automatic activation or mandatory YAML.

# 0.8.0-alpha12 — OTA Service & Installed Firmware Reconciliation (host increment)

- Serialized, caller-bound local upload and supervisor service, bounded chunks and deadlines, no replacement of active/staged job, explicit recovery and authorization.
- Individually authenticated installed identity query/report bound to the exact signed manifest and live session. Persistent CONFIRMED phase distinct from STAGED, including ambiguous commit recovery. No remote activation or LAN endpoint.
- Both radio schedulers tested with the service and simulated bootloader; existing LZMA and OTA policies retained. Target and hardware gates remain open.

# 0.8.0-alpha11 — Device Integration & Activation (local host increment)

- DeviceBootLifecycle connects explicit local activation to BootManager and a restart action, then drives deadline, independent live association and local health checks through a serialized node loop hook.
- Gateway supervisor authorizes boot health for the exact persisted STAGED manifest under current policy. A bounded 240-second authorization can rebind after re-association of the same MAC; the node still has its original 180-second validation deadline. Cancel/recover revoke authorization.
- Signed staged transfer through actual gateway/node simulated loops, simulated partition selection/restart, fresh association and health confirmation. No automatic target owner, ESPHome safe_mode integration, network uploader, compact SDK build or hardware qualification.

# 0.8.0-alpha10 — OTA Supervisor & Gateway Upload Core (host increment)

- Local durable 240-byte job journal, exact manifest binding and policy reauthorization, explicit resume, terminal staging observation and ambiguous commit recovery. NVS adapter and POSIX reference store.
- Bounded sequential POSIX bundle ingress, validation before atomic publication, private temporary file, preserve old package on rejected upload. No network listener or ESP32 VFS integration.
- Real scheduler simulations use the local persistent supervisor; activation, boot manager lifecycle, compact LZMA SDK and target qualification remain open.

# 0.8.0-alpha9 — Local Runtime Integration & Authenticated Boot Health (host increment)

- Locally authorized packed bundle job driven by actual gateway scheduler, with node staging owner on the authenticated RX route. Pinned file and session, terminal driver state, interframe guard, selective status, pause/reopen from durable checkpoint and ordinary traffic precedence.
- Association-scoped unique query allocation for packed runtime and boot health; reject delayed authenticated STATUS from prior jobs on same association.
- Authenticated boot challenge/response carries exact release, image length and SHA-256. Locally armed gateway readiness, fresh correlated challenge and query, bounded response freshness/deadline. No automatic boot confirmation or public activation.
- Both simulated radio backends, signed file-backed delta transfer and host crypto/codec/regression qualification. Actual ESP32 target/SDK, upload, startup supervisor, other writer/confirmation exclusivity and hardware qualification remain open.

# 0.8.0-alpha8 — Boot Validation & Rollback (host increment)

- Atomic 412-byte boot journal with trusted release floor, installed/pending signed manifests and partition addresses. Persist intent before boot selection, approval before IDF confirmation, and new floor only after confirmed image and retirement of the exact consumed staging checkpoint.
- Local-only boot manager with signed staged image rehash, cooperative boot ownership, fresh challenge/current association health proof contract, 180-second deadline, rollback, and reconciliation after ambiguous NVS/boot calls. No automatic provisioning or acceptance of externally auto-confirmed candidates.
- ESP-IDF adapter verified against stubs, not target hardware. Requires installed rollback-enabled bootloader and exclusive application-controlled confirmation; no ESPHome safe_mode integration, live radio proof wiring, public activation, target SDK or gateway upload yet.

# 0.8.0-alpha7d — Firmware Management & Cooperative Ownership (host increment)

- File-backed immutable LAPBND01 bundle with authorized manifest, complete RAW/LZMA package and optional delta; bounded random-access records, pinned file lifetime and fail-closed read errors. Offline atomic publication tool.
- Read-only ESP32 running-partition identity adapter; SHA-256 over explicit trusted installed image length, not full partition padding or version labels. No automatic installed metadata provisioning yet.
- Shared RAII ownership arbiter for raw/packed staging, cooperative other-OTA and boot owners. Native ESPHome OTA writers must participate or be disabled before operational enablement. No public upload, target SDK or boot selection.

# 0.8.0-alpha7c — Independent Runtime Airtime & Authenticated RX (host increment)

- One atomic per-device checkpoint for aggregate and independent qualified EU868 low/high subband debt. Migrate legacy aggregate into both bands, preserve duty reserve and laboratory aggregate cap. Force checkpoint after ambiguous write/refresh; reject corrupt records. No downgrade credit.
- Locally armed authenticated version-5 RX routes in gateway/node loops; one consumer, individual credentials, retained nonce/replay state over pauses, pinned association and PHY, shared session lifetime. Connect packed sender/staging authenticated message ingress.
- Both simulated radio backends and signed LZMA/delta host transfer through RX routes, wrong-base full fallback and failure regression. Public manager, durable package storage, shared flash ownership, running-image identity, release floor and target SDK/boot qualification remain open.

# 0.8.0-alpha7b — Runtime FAST and Individual OTA Credentials (host increment)

- Optional high-band ceiling at 869525 kHz in the existing shared durable airtime ledger; explicit EU868 opt-in, 20% OTA reserve, all cross-band debt retained. No separate operational counters or automatic PHY change. Lower-band service can be blocked by high-band debt until expiry.
- Static optional per-node OTA roots, validated catalog and single-use association-bound session KDF; ordinary shared-root protocol unchanged. No OTA RX dispatch or public activation; runtime owner must retain sequence state across pauses.
- TX completion state distinct from in-flight admission; test sequential FAST TX in both directions with individual roots in both radio backends. LZMA SDK retrieval unavailable; retain host liblzma reference.

# 0.8.0-alpha7 — Packed OTA Orchestration (host increment)

- Strict LAPDLT01 package index, exact base identity selection, full fallback, authenticated PLAN and RECORD_PART messages; independent sector records and selective ACKs; durable decoded offset unchanged.
- Gateway prepared-frame/driver-completion adapter and locally armed packed staging RX adapter; failed driver attempt consumes a fresh nonce but not logical progress. Host tests use real AES-GCM, ECDSA and liblzma, random loss and restart. No live routing or automatic activation.
- FAST reference ledger tests at 869525 kHz with 20% reserve and reboot debt. Operational shared ledger remains conservative and FAST remains disabled; no second live counter or NVS migration introduced.

# 0.8.0-alpha6 — Firmware Delta Updates (host foundation)

- LZMA1 preferred for offline full or differential independent 4 KiB sector records, fixed 4 KiB dictionary, lc=3/lp=0/pb=2 and end marker. Raw fallback; LZ4 remains available from alpha5 for comparison. Reference liblzma decoder with capped allocations; optional SDK adapter awaits actual SDK sources and target build.
- Sector instructions COPY from a verified exact immutable base image (including relocated sequences) and LITERAL; choose smallest RAW/LZMA/delta/delta+LZMA record. Reconstruct in existing sector buffer, preserve checkpoint and final signed target SHA-256. No modification of running image. Reject invalid lengths, offsets, wrong base, and malformed streams.
- Signed synthetic image reconstruction, full fallback, fault and resume, malformed-input tests and sanitizer qualification; benchmark multiple LZMA block sizes. No real ESP32 firmware pair, no live delta framing, target SDK/flash/RF qualification, credentials or activation.

# 0.8.0-alpha5 — Firmware Compression (host foundation)

- Independent 4 KiB raw/LZ4 records, offline packer, allocation-free bounded decoder into existing sector buffer; raw fallback avoids compressed payload expansion. No change to signed original image identity or checkpoint layout.
- Signed receiver packed-sector ingress with unchanged durable commit and final SHA-256. Host tests against liblz4, malformed inputs, fault and resume; comparison with DEFLATE, LZMA2 and Zstandard on a compiled host sample and synthetic data.
- No compressed radio framing, operational RX, target build, activation or FAST enablement. LZ4 is a low-memory baseline, not a final compression-efficiency decision.

# 0.8.0-alpha4b — Runtime TX & Shared Airtime Ledger (host qualification)

- Gateway and node use the same existing durable counter for ordinary and internal OTA TX; no new runtime airtime NVS namespaces. Normal OTA cap is 80% of the ordinary limit; explicit laboratory lease is supported, retaining debt. FAST remains closed in production.
- One bounded prepared OTA TX slot, bound to association/PHY, serviced after ordinary queues; pending frames expire, retuning invalidates them, rejected TX retains conservative debt, async buffers survive completion.
- No production OTA RX, public arming, credentials provisioning, boot activation, or new mandatory YAML.

# 0.8.0-alpha4 — ESP32 Flash Staging (target adapter, host qualification)

- ESP-IDF inactive application partition adapter with boot/running/target checks, sector erase/write/readback, encrypted tail alignment and streamed SHA-256. NVS checkpoint binds running address and inactive partition address, subtype and size; no automatic erase of a conflicting checkpoint.
- Authenticated staging RX building block, explicitly locally armed, owns its bounded receive window only while armed; prepares encrypted status without radio transmission. Caller must hold exclusive OTA ownership and provide individually authenticated session and trusted release floor.
- Host stub fault-injection tests and actual OpenSSL signature/AES-GCM verification. No live dispatch, shared ledger migration, boot activation, mandatory YAML or existing runtime NVS changes.

# 0.8.0-alpha3 — OTA Transport & Dedicated Airtime Budget (host foundation)

- Dedicated authenticated OTA frame v5, domain-separated session keys, manifest fragments, chunk/window polling, status correlation, bounded retry and resume after a new session.
- Sender preparation is separate from TX admission; reference durable subband manager reserves 20% for ordinary traffic and charges all traffic on the same ledger per subband. Explicit laboratory override expires and does not erase debt.
- No production OTA dispatch, credential provisioning, flash adapter, activation or new YAML controls. Existing runtime rejects OTA frames. Candidate manager must replace (not supplement) the existing ledger before deployment.

# 0.8.0-alpha2 — Resumable Transfer Engine (host foundation)

- Bounded receiver: 128-byte chunks, one 4 KiB sector window, selective bitmap, strict offsets and duplicate checks.
- Manifest-bound 44-byte checkpoint, durable data before checkpoint, reopen after any I/O failure, full SHA-256 verification before success.
- Host signed fixtures and randomized interruption/fault injection. No RX integration, ESP32 storage adapter, airtime or mandatory YAML/NVS changes.

# 0.8.0-alpha1 — Secure Firmware Manifest (host foundation)

- Fixed-size canonical signed manifest for one target, pinned P-256 signer, SHA-256 image identity, release floor and partition capacity checks.
- Offline signing utility and C++ host verification with OpenSSL; ESP-IDF mbedTLS adapter supplied but not target-built or connected to node RX. No firmware transfer, flash writes, boot selection or OTA override.
- Specify separate OTA traffic reservation and per-subband accounting; laboratory override remains isolated and explicitly configured.

# 0.7.0-RC1 — Network Consolidation

- Apply the conservative candidate lease/finalization reserve to manual as well as adaptive migration. Refuse manual migration during an active link survey or if the radio is failed/unavailable.
- In authenticated node RX, invalidate an expired committed trial before replaying a cached receipt or processing a late VERIFY/FINALIZE. Keep the durable gateway decision authoritative after commit; rejoin rather than unilateral rollback.
- Add simulated targeted preference-write failure and expired-lease delivery boundary cases; maximum-registry migration qualification. Document remaining shared-root trust limitations and staged OTA design/budget. No new wire/NVS schema or mandatory YAML.
- Local candidate only; ESPHome target/RF/HA and sustained adaptive-power qualification pending.

# 0.7.0-alpha8 — Coordinated Adaptive Network (explicit trials)

- Opt-in gateway `adaptive_network` with native channel and SF trial buttons and shared status. Re-evaluate current recommendations on request, require complete known-power link evidence and idle strictly associated network.
- Reuse the group migration, verify the candidate in two authenticated first-attempt rounds per member with 6 dB observed bidirectional margin and unchanged power before durable persistence; reserve finalization time, recover on failure, invalidate baseline evidence.
- No wire/NVS schema changes, no autonomous initiation, no change to manual migrations. Target and physical qualification pending.

# 0.7.0-alpha7 — Multi-node Traffic Optimization

- Default-on optional associated-node telemetry spacing: add at most 5% of the nominal period, capped at 5 s; independent identity/epoch/sequence hash. Snapshot retry spacing uses a bounded PHY-aware window. No TDMA or wire change.
- Advance gateway peer cursor after a transmission instead of each idle loop; keep ACK/join precedence, select queued STOP before ordinary work on eligible peers, and ordinary work before survey retries. No preemption of an in-flight command or guarantee of emergency stop.
- No mandatory YAML or NVS changes; `traffic_spacing: false` disables the new node spacing. Target and physical qualification pending.

# 0.7.0-alpha6 — Adaptive TX Power Control (bounded trials)

- Capture the applied gateway setting (from the local radio manager) and the authenticated node power for fixed-PHY link surveys; invalidate evidence on detected power changes.
- Add separate uplink/downlink power recommendations based on five first-attempt paired samples and an estimated residual 8 dB margin after a 2 dB reduction; shared gateway recommendation requires every member to qualify.
- Add opt-in authenticated temporary node PowerTrial operation, 180 s nominal lease, 300 s minimum interval between starts, local rollback on expiry or session loss, no NVS writes. No autonomous initiation or permanent adjustment.
- Advertise capability and last reported trial state in receipt flags; add native report and trial button. Prevent PHY migration and local gateway power changes during a known trial, and reject conflicting node settings during the lease.
- No mandatory YAML or NVS schema change. Upgrade all participants together. Target/RF qualification pending.

# 0.7.0-alpha5 — Channel & PHY Recommendation

- Add independent diagnostic channel and one-step SF trial recommendations with freshness, full network coverage, local policy filtering, sampled bandwidth coverage and worst-link margin guards.
- Expose `proxy_rf_recommendation` Native API text sensor; cache RF aggregation and refresh recommendations on link/PHY changes. No radio commands or new RF traffic.
- No mandatory YAML/NVS or RF wire changes. Target and physical qualification pending.

# 0.7.0-alpha4 — Link Quality Intelligence

- Add bounded per-peer diagnostic evidence from authenticated five-probe surveys, minimum paired directional SNR margins, confirmation fractions and Wilson lower bounds.
- Reject incomplete, offline, expired or different-PHY evidence; clear old survey on new association. Add `proxy_link_quality` Native API text sensor. No new RF traffic or automatic changes.
- Add host and both simulated transport checks. Target and physical qualification pending.

# 0.7.0-alpha3 — Distributed RF Measurement Aggregation

- Retain up to four fresh authenticated passive observations per stable remote slot and an optional local gateway source; expire after 15 minutes, clear on explicit member removal, no persistence.
- Aggregate equal-weight per-source linear RSSI power, strongest peak, mean and worst per-source sampled occupancy; preserve coverage and online masks. Reject incompatible local monitor frames and throttle local continuous updates.
- Expose `proxy_rf_network` native diagnostic report. No new RF traffic, format, mandatory YAML or NVS changes; no autonomous RF adjustments. Target/RF qualification pending.

# 0.7.0-alpha2 — Remote passive site survey (bounded first increment)

- Add an optional receive-only ten-centre remote RSSI sweep on the legacy synchronous radio, shared survey statistics, bounded acquisition and verified restoration before reporting.
- Extend authenticated immediate-command receipts with an opt-in capability and bounded 40-byte report; retry reuses the cached receipt, with no second acquisition. Add native start/report controls and extend gateway RX guard for scan replies.
- Explicitly exclude the async backend from raw SPI scanning. It continues to support ordinary radio transport and the alpha1 link survey. Include `lora_survey_core` in tracker external components. No new NVS keys; target/RF qualification pending.

# 0.7.0-alpha1 — Distributed link survey (first increment)

- Add an on-demand authenticated fixed-PHY survey of the operational link using five bounded immediate Ping/Receipt exchanges and per-peer results, including direction-specific RSSI/SNR, admitted TX count and confirmation statistics.
- Expose native diagnostic start/cancel buttons and report text sensor. Ordinary commands and telemetry take priority before new probes. Retain the report in RAM, stop on policy or session/PHY interruption, and use existing authenticated receipt matching and durable airtime admission.
- Remote passive spectrum scans, aggregation and adaptive RF changes remain open. No RF layout, YAML or NVS format change. Target build and RF qualification pending.

# 0.6.0-RC1 — Architectural consolidation

- Default to authenticated association in the gateway schema and reference YAML; explicit non-associated diagnostic path remains for controlled testing, not recommended for deployment.
- Reclaim expired partial reassembly buffers, retaining the replay floor. Permit retransmission of a complete snapshot when listener/replay persistence fails, without publishing before durable acceptance.
- Expose an epoch only after successful durable commit; reject zero boot/sequence in membership and watermark checks.
- Add fault injection for NVS open/write/commit, eight-peer randomized fragment delivery, and integrated radio recovery scenario. No new RF frame layout or NVS schema.
- Consolidate current protocol and deployment documentation. Candidate only; ESP32 and physical qualification pending.

# 0.6.0-alpha15 — Performance & Memory Optimization

- Serialize canonical fingerprint states directly without cloning metadata; allocation-free bounded duplicate checks and exact descriptor vector reservation.
- Reuse accepted virtual entity metadata for compact/delta updates, transfer accepted snapshots by move after replay commit.
- Single bounded contiguous reassembly buffer per peer; move completed payload instead of retaining fragments, support tail-first delivery.
- Add reproducible host allocation benchmark and 13-domain fingerprint/eight-peer tests. No new wire, YAML or persistence format. Target memory, CPU and RF qualification pending.

# 0.6.0-alpha14 — Additional Native Entity Types

- Add Fan, Lock, Valve schemas and node adapters, compact states (3/1/2 bytes), native API mapping and capability-checked remote commands.
- Use existing property delta, compression and authenticated transport; extend queued STOP priority to Valve. Reject PIN-required locks and unsupported commands.
- Add virtual actuator test fragment, dedicated codec/native parser tests and end-to-end simulated radio tests; ASan/UBSan and host regressions passed. Physical and target compile remain pending.
- Writable Text, Water Heater, Fan presets and Climate extensions deferred; see [additional actuators](docs/additional-actuators-060-alpha14.md).

# 0.6.0-alpha13 — Generic Property Serialization

- Shared compile-time property layouts and generic selected-property differ/merge codec for Light, Cover and Climate.
- New `00 FA` state delta with nested composite property bitmaps; removes `00 FB` decoder. Scalar deltas and full snapshots are unchanged.
- Sparse Light/Climate commands with plaintext marker `03` and atomic selected properties; rejects previous fixed composite command layouts. Other commands unchanged.
- Existing semantic validation, authenticated transport, adaptive compression, ACK/retry and airtime policy retained.
- Host regression cases, both transport simulations, exhaustive property masks and ASan/UBSan passed; ESP32 and RF qualification pending. Distribution suspended; cumulative patch later.
- See [generic property serialization](docs/generic-properties-060-alpha13.md).

# 0.6.0-alpha12 — Protocol optimization and adaptive compression

- Bounded LZSS snapshot envelope, actual PHY airtime selection, raw fallback; authenticate before decompression.
- Compact delta bitmap (1–4 bytes), new marker, intentional break with prior delta formats.
- Compare optimized full/delta payload airtime; preserve complete periodic refresh and immutable retries.
- Host benchmark, malformed-input and compressed retry regression tests; update all endpoints together. Hardware and distribution pending.

# 0.6.0-alpha11 — Generic entity engine and adapter registry

- Compile-time schema registry for ten entity families: state representation, trait codec, operation, native API IDs, extended catalog and event policy.
- Common trait/state serialization dispatch, state comparison, native request routing and gateway command validation; unified node reader/command adapter bound to the frozen catalog index.
- Preserve existing wire IDs, formats, limits, authorization, live validation, airtime and transport. Alpha10 golden byte fixtures cover all ten families; release identity strings intentionally change.
- First-stage refactor; native ESPHome domain discovery/calls and type-specific composite codecs remain necessary. No generic property-level wire format or adaptive compression in this release.
- No hardware qualification claimed. User distribution and cumulative hardware session deferred.

# 0.6.0-alpha10 — Native Climate entities

- Extended Climate catalog, 14-byte state and atomic authenticated mode/setpoint commands.
- Single/dual targets, live partial-range validation, missing-state reporting and delta/event transport.
- Optional fan, swing, preset and humidity features deferred; cumulative physical validation tracked separately.

# 0.6.0-alpha9 — Native Cover entities

- Extended Cover catalog, compact position/tilt/motion state, native commands and ordinary delta/event transport.
- Bounded per-peer STOP queue priority and conservative cancellation of pending motion; no guaranteed emergency stop.
- Host-only compression benchmark and architecture study; operational wire compression not implemented. See `docs/native-cover-060-alpha9.md` and `docs/entity-abstraction-compression-060-alpha9.md`.

# 0.6.0-alpha8 — Native Light entities

- Extended Light catalog, native API messages, 12-byte target state, delta/event support and atomic authenticated commands.
- Optional transition, capability/range validation, no flash/effects. Existing radio policy and prior wire layouts retained.
- See `docs/native-light-060-alpha8.md` and `tests/host-results.txt`.

# 0.6.0-alpha7 — Native Select and movement-aware telemetry

- Native Select discovery, ordered option metadata, one-byte radio state, schema-bound authorized option commands and default event updates. Reject unsupported legacy catalogs, invalid options and runtime option-list changes.
- Optional `event_thresholds` for numeric sensors, and `gps_min_distance` for the latitude/longitude pair; periodic full updates and shared event/airtime guards remain.
- Gateway-first upgrade, unchanged keys, NVS and physical radio settings. See `docs/select-thresholds-060-alpha7.md` and `tests/host-results.txt`.

# 0.6.0-alpha6 — Delta state transport

- Authenticated `00 FD` sparse event updates with 32-bit bitmap, exact acknowledged base sequence and schema fingerprint; full refresh and descriptor recovery retained.
- Gateway reconstructs full state before committing replay watermark; unchanged state availability refreshed, malformed or orphan delta rejected.
- Optional `delta_updates` (default true); legacy catalog disables deltas. Gateway-first upgrade, no required YAML or NVS changes.
- See `docs/delta-state-060-alpha6.md` and `tests/host-results.txt` for scope and qualification.

# 0.6.0-alpha5 — Extended entity capacity and metadata

- Bounded extended descriptor marker `00 FE`, 32 entities, 1280 bytes and eight authenticated 160-byte fragments; unchanged physical frame size. Legacy `00 FF` typed and numeric descriptors remain decodable with their original limits.
- Native ESPHome icon, entity category and numeric state class propagated through the virtual API and included in catalog fingerprints. Explicit `extended_catalog: false` fallback, default true. Object IDs, keys and actuator authorization unchanged.
- Bounded 60 s assembly deadline and 10 s inter-fragment idle limit and 20 s radio scheduling hold for larger snapshots, retry restart handling, longer association trial and duplicate-final response window; preflight complete large-attempt airtime, retain durable per-fragment reservations. Updated passive Proxy header matcher and capacity diagnostics.
- Gateway-first upgrade; no mandatory YAML, card or NVS changes. See `docs/extended-catalog-060-alpha5.md` and `tests/host-results.txt` for qualification scope.

# 0.6.0-alpha4 — Change-triggered state updates

- Early authenticated snapshots for binary sensors and authorized switches/numbers, opt-in numeric/text sensors, state validity detection and numeric display-precision comparison. Minimum early-update interval defaults to 10 seconds; latest-state coalescing, not an event journal.
- Keep periodic snapshots, remote actuator follow-up, catalog schema, ACK/retry behavior, GNSS guard, PHY and durable airtime policy. No changes to wire format, NVS keys or frontend.
- Log eligible but non-authorized actuators and event catalog summary. Unknown object IDs fail closed. No mandatory YAML change; optional `event_updates`, `event_min_interval`, `event_entities`.
- Gateway and node version labels updated. Host tests and both simulated transport backends pass. Target compilation and physical qualification pending; see `docs/event-updates-060-alpha4.md`.

# 0.6.0-alpha3 — Authorized actuators and extended PHY

- Native opt-in Switch, Button and Number discovery and authenticated commands, catalog binding, validated numeric range and step, receipt deduplication and authoritative state snapshots.
- SF6–12 and ten native bandwidths, CR4/5–4/8 retained; preamble 8–32 (SF6 >=12), local policy and estimated 3.5 s maximum-frame admission. Legacy PHY encodings preserved; new combinations in RENDEZVOUS only.
- Gateway-first upgrade, then all nodes before migration. No mandatory YAML/card changes. Host codec and both simulated transport backends pass; physical target build and RF qualification pending. See `docs/actuator-entities-060-alpha3.md`.

# 0.6.0-alpha2 — Typed sensors and laboratory frequency plan

- Automatic binary and text sensor discovery, native virtual API types, shared stable IDs, missing-state semantics and bounded UTF-8 text. Optional `exclude_entities` filters all supported types. Legacy numeric-only snapshots remain byte-compatible.
- Typed full/compact state codecs, schema comparison, dirty tracking and native API messages. Keep 16 total entities and the 640-byte descriptor limit; reserve worst-case text size and reject an oversized catalog before TX.
- Explicit LABORATORY profile defaults to 275 centres on a 25 kHz grid. Nominal bandwidth checks admit 269 centres at BW250. Custom allowlists remain restrictive; EU868 and LICENSED plans unchanged. Extended authenticated PHY/transaction coding and NVS recovery preserve legacy codes.
- Rebuild gateway first, then every node before an extended migration; no card, secrets or mandatory YAML change. Preserve NVS, existing power limits and airtime accounting. RF laboratory operation requires appropriate authorization or a conducted/shielded setup.
- Host codec and transport simulation checks pass on both backend models; target compilation and physical RF qualification remain open. See `docs/typed-entities-060-alpha2.md`.

# 0.6.0-alpha1 — Automatic numeric entity discovery

- Enumerate the native numeric sensor registry at late setup; reuse native metadata and stable object IDs. Automatic mode when the explicit sensors list is omitted. Manual mapping remains supported.
- Exclude internal, disabled-by-default and optionally selected sensor IDs; skip unsupported sub-devices with a warning. Validate IDs, metadata, reserved keys and descriptor size before radio TX.
- Preserve reference tracker metadata in native YAML and make its NMEA fix guard explicit in automatic mode. Generic automatic nodes no longer suppress sensors named Speed or Altitude without a GPS.
- No gateway, card, wire or NVS changes. Node-only rebuild. Typed entities and actuators deferred. See `docs/automatic-entities-060-alpha1.md`.

# 0.5.3-alpha2 — Passive structural protocol evidence

- Read bounded candidate headers on successful Site Survey RX; validate documented structural fields for Proxy, Meshtastic and MeshCore. Report match/other/unread; no authentication claims, message decoding or raw header/identity exports.
- Optional YAML replacement of four external profiles; live Proxy remains fixed slot 1. Stable five result entities and ten-visit progress. Generic family does not read frame bytes.
- Slot-indexed reports and card header evidence, backward-compatible alpha1 display, UI2 animation retained. Canonical filename `frontend/lora-spectrum-card.js`; delete old `frontend/lora-survey-card.js`.
- Gateway-only rebuild, no mandatory YAML, no changes to tracker/wire/NVS. Host/simulated-browser tests passed; target compilation and real header reception remain to qualify.

# 0.5.3-alpha1-ui2 — Site Survey frontend redesign

- Compact responsive profile table with MHz, PHY parameters, RX counts, absolute peak RSSI bars, observation time and explicit preamble/header/error indicators. Distinguish no activity, no measurement and unavailable reports. Results remain candidate PHY evidence only.
- Animated radar, active row highlight, ten completed-visit segments based on the actual pass/profile state, local Stop button, and summary counters based on published results. No interpolated time or assumed dwell duration. Sort by RX, RSSI or frequency after the scan; stable scan order during acquisition. Respect reduced motion.
- Preserve existing UI1 button interlocks and spectrum behavior. No firmware, wire, YAML or NVS changes. Node parser and Chromium simulated state-feed regression.

# 0.5.3-alpha1-ui1 — Frontend first-press fix

- Accept Home Assistant button state `unknown` before first press; still reject missing/unavailable button entities. Preserve strict validation of numeric/select states and radio-mode interlocks. Display Site Survey start blockers explicitly. No firmware or YAML changes.
- Chromium regression uses initially unknown buttons and verifies Site Survey press, missing/unavailable handling and existing chart/controls behavior.

# 0.5.3-alpha1 — Passive Site Survey

- Five candidate PHYs: current proxy, three European Meshtastic presets, MeshCore Narrow. Two bounded RX-only visits per profile; automatic restore; explicit distinction between latched preamble/header/RX/error evidence. No payload reads or network identification claims.
- Optional site panel in existing Spectrum Analyzer card, with shared Stop, progress and five results. Default 15 s per visit, configurable in YAML; no mandatory configuration change. Gateway rebuild only; no wire/policy/NVS change.
- Final spectrum performance counters published after Stop, single sweep and timeout. Alpha4 field log demonstrates 157–549 ms typical acquisition at 58.6 kHz; final tracker snapshot and ACK confirm recovery.
- Host and simulated browser qualification; new site receive path target/RF qualification pending. See `docs/site-survey-053-alpha1.md`.

# 0.5.2-alpha4-ui1 — Spectrum Analyzer frontend only

- Unified responsive card, stable controls and canvas redraws, matching frequency axes, waterfall legend and time labels, marker, fixed selectable RSSI scale, integrated staged acquisition controls and presets. New `custom:lora-spectrum-card` element and cache-independent resource path. No firmware changes.
- Node decoder tests and real Chromium regression with simulated Home Assistant passed. Live HA validation remains open. See `docs/spectrum-ui-alpha4-ui1.md`.

# 0.5.2-alpha4 — High Performance Spectrum Analyzer

- Shared legacy gateway monitor now uses the RF-BENCH1 GFSK/XOSC microsecond path and bounded high-frequency loop slices; default Balanced, Fast, Ultra Fast and Precision presets, runtime frequency plan, RX bandwidth, threshold, timeout and publication FPS. Old YAML accepted; sampling/spacing/pause replaced by presets.
- Optimized linear-power LUT statistics, latest complete frame rate limiting, session Max Hold across all acquired sweeps (two additional optional chunks), browser FPS, display zoom and gateway controls card. No protocol, tracker, NVS, policy or native gateway/manager version change. Standalone acquisition unchanged; original benchmark retained.
- Host regression including 1000 simulated full sweeps, LUT comparison and coherent hold decoding. Target build, physical speed, RF calibration, native async support and remote coordination remain open. See `docs/fast-monitor-052-alpha4.md`.

# 0.5.2-rf-bench1 — Experimental acquisition benchmark (alpha3 overlay)

- Add an explicit gateway RF benchmark button and bounded exclusive RX-only test suite: 12 cases, 28 fixed 141-bin sweeps, normal/fast loop, RC/XOSC standby, separate BUSY polling comparison, LoRa/GFSK, multiple sample counts and settle/spacing comparisons.
- Microsecond acquisition metrics, paced diagnostic traces, heap snapshots, CSV log parser. Stop/180-second deadline/error restore the native operational PHY; verify RX and LoRa packet type, inhibit TX on restoration failure. No protocol, NVS format, policy, tracker, production survey timings or card changes.
- Host simulation verifies orchestration and safety guards, not RF timing or target build. Alternative driver and hardware Spectral Scan comparisons remain future experiments. See `docs/rf-bench-052.md`.

# 0.5.2-alpha3 — Exclusive passive monitor

- Replace shared Hybrid scheduling with continuous exclusive receive-only monitoring, retaining a one-shot sweep option. The gateway retains the lease during inter-sweep delays; Stop, completion (one-shot), safety deadline or errors restore the full operating PHY. Default deadline 300 s, configurable 30–1800 s, includes waiting for acquisition. No gateway LoRa transmission or airtime reservation while the radio is owned by Monitor. Reject remote commands rather than replaying them after Stop. Native Wi-Fi/API/OTA remain configured.
- Preserve the existing entity IDs, radio policy, wire format, NVS and standalone scanner. Update card label and RSSI axis; gateway-only rebuild from alpha2. Node-side coordinated silence and the protocol-aware one-shot Site Survey are planned, not implemented. Remote nodes may continue transmitting; their individual airtime is not bypassed.
- User reported shared alpha2 scanning works in Home Assistant. Alpha3 host and simulated radio tests are not target/RF qualification. See `docs/monitor-mode-052-alpha3.md`.

# 0.5.2-alpha2 — Shared gateway spectrum survey

- Optional legacy SX126x receive-only scanner with shared radio leases, Hybrid and bounded Single sweep, explicit start/stop, transport priority and verified RX restoration. Failed restoration inhibits radio scheduling and retries; native LAN API/OTA remain configured. No protocol/policy/NVS changes. No tracker rebuild from alpha1-fix1.
- Common survey statistics and chunk codec, optional `single` Lovelace action and live status, full remote/local shared gateway examples. Standalone probe retains its function; explicitly include `lora_survey_core` in its external component allowlist.
- Simulated hardware, host regression and card tests pass; target ESPHome validation/compilation, RF and HA testing pending. Continuous exclusive network-coordinated suspension and async shared radio are deferred. See `docs/shared-survey-052-alpha2.md`.

# 0.5.2-alpha1-fix1 — Xtensa airtime checkpoint compilation fix

- Specify the `uint32_t` template argument of `std::min` in `DurableAirtimeBudget::reserve`; on Xtensa the literal is `unsigned int` while the rounded expression is `unsigned long`. Preserve the existing rounding and cap.
- Regression compiles the actual checkpoint expression with both unsigned integer representations. Host simulation and target builds are separate qualifications. Rebuild gateway and tracker; no protocol, RF policy, NVS or YAML changes.

# 0.5.2-alpha1 — Airtime recovery and passive spectrum survey

- Reserve 10% of the normal airtime ceiling for control, expose gateway and authenticated node airtime diagnostics and rate-limit discovery suppression warnings. Preserve durable accounting and conservative reboot aging.
- Explicit LABORATORY-only opt-in, volatile 30-minute override, native gateway and virtual node enable/disable buttons; normal policy retained outside laboratory, no debt reset. Update gateway first then nodes; existing YAML stays valid.
- Independent RX-only `lora_survey` SPI probe, bounded RSSI sweeps, linear mean/peak/P10/occupancy, coherent chunk delivery and optional Lovelace card. No shared radio or protocol recognition yet. Host and simulated tests pass; target compilation and physical qualification pending. See `docs/airtime-and-survey-052-alpha1.md`.

# 0.5.1-rc6 — Restart recovery and airtime diagnostics

- Bounded authenticated gateway restart hint on the committed operating PHY; same gateway MAC, strictly newer epoch, matching network/mode and normal fresh association required. Default enabled, optional `restart_announcements: false`. All traffic is charged to the existing budget. Timeout-based recovery remains intact.
- Periodic conservative checkpoint of expired airtime debt even while idle. No credit for powered-off time; failed downward write preserves old debt. Native `LoRa gateway airtime budget` diagnostic reports gateway used/remaining milliseconds, not remote debt or RF occupancy.
- Keep RC5 staged unified Apply, unanimous consensus, finite SCAN catalog, NVS layout and qualified PHY range. Host regressions and restart tests on both simulated TX backends; target/real multi-node qualification pending. Update both firmware builds. No mandatory YAML edits. See `docs/network-manager-051-rc6.md`.

# 0.5.1-rc5 — Unified network profile and finite SCAN catalog

- Stage frequency and all shared modulation parameters; one `LoRa apply network profile` transaction. No retune or NVS write on Select/Number changes. Invalid or inadmissible drafts remain editable; after an admitted transaction completes or rolls back, synchronize every shared control with the actual profile. Local power remains independent. The legacy YAML `apply_modulation` key is retained.
- SCAN supports four bounded modulation presets, configurable through `radio_policy.scan_modulations`, crossed only with qualified allowed channels. Full PHY authenticated in Request/Offer/Confirm; each node independently validates its catalog before READY. No gateway windows in SCAN. Prefer the last confirmed PHY in RAM with bounded jittered retries before a sweep; cold boot starts on the common bootstrap PHY.
- Keep the existing RC4 PHY limits, NVS encoding and airtime policy. Improve node migration logs to include the full PHY. No new required YAML settings. Update both firmware builds before SCAN modulation migration.
- RC4 single-node shared PHY transaction confirmed in field logs; RC5 host qualification is not a target build. Multi-node hardware, expanded SF range, fast authenticated reboot beacon and spectrum/network survey remain pending. See `docs/network-manager-051-rc5.md`.

# 0.5.1-rc4 — Qualified shared PHY migration

- Extend unanimous transactions to frequency, SF7–9, BW125/250, CR4/5–4/8 and preamble 8–32 in RENDEZVOUS mode; separate operation codes and atomic persisted PHY, authenticated full-profile handoff.
- Preserve automatic frequency Select and independent local power. Stage modulation and apply once; return-to-bootstrap restores the full PHY. Initialize membership action status without changing entity identity.
- PHY-aware durable airtime and longer receipt/ACK/transaction deadlines when needed; no increase of policy caps. SCAN explicitly remains fixed-modulation until a finite shared scan catalog is implemented.
- Host regression and three-node simulated PHY qualification on both backends. ESPHome/ESP-IDF compilation and actual RF qualification pending. See `docs/phy-migration-051-rc4.md`.

# 0.5.1-rc3-fix1 — ESPHome Select compilation fix

- Explicitly publish `size_t{0}` for the member selector during setup and after a removal request. ESPHome 2026.11.3 also provides string and pointer overloads; literal `0` is ambiguous.
- Mirror the native overload set in the host stub and exercise both zero-index publication paths.
- Gateway Radio Manager reports the FIX1 suffix. No changes to the node, wire protocol, NVS layout, YAML, or migration logic.
- For installation from RC2, update both gateway and tracker as required by RC3. A tracker already running RC3 does not require recompilation for FIX1.

# 0.5.1-rc3 — Unanimous channel migration and member administration

- Freeze all durable members (one to eight) at transaction start; refuse offline/unassociated members, in-flight join candidates or busy command queues. PREPARE and COMMIT run on the old channel, VERIFY and FINALIZE on the candidate. A per-transaction token binds the phases; authenticated receipts correlate the exact addressed command. No retune before every READY. No durable new channel before every VERIFY.
- Directed sequential phase commands, bounded retries and local trial lease. A partial failure before the durable decision returns the gateway to the previous operating channel; a finalization failure after the durable decision retains the new channel and waits for rediscovery. Both discovery modes reconcile with the NVS-selected channel on reboot.
- RENDEZVOUS offers may carry an authenticated operating-channel handoff; only the joining node retunes, never the existing network. Randomized search timing reduces lockstep with periodic windows. SCAN still has no discovery windows.
- Explicit offline member removal from native HA controls, durable tombstones, stable remaining slots/ports and refusal of stale selected identities. Removal is not revocation of the shared network key.
- Requires updating both gateway and nodes for migration; YAML and secrets are unchanged. Fixed PHY, conservative common airtime budget, up to eight registered devices. No claim of RF qualification or solution to the 869.525 MHz field failure.

# 0.5.1-rc2 — Multi-node registry and independent sessions

- Cumulative from FIX1, including FIX2 automatic Select migration and rollback; no wire format or YAML change.
- Eight persistent MAC slots, original slot-zero watermark and API port retained, independent candidate/session keys, descriptors, reassembly, replay, command and ACK state.
- Per-slot TCP endpoints and mDNS delegates; independent state and disconnection; global half-duplex TX scheduling and shared durable airtime budget.
- Enrollment persists only after authenticated confirmation (or first validated legacy snapshot for the original peer). Offline membership survives reboot. Registry capacity is bounded; no implicit removal or eviction.
- Fail closed on network-profile changes when more than one node is registered. RC3 will implement unanimous migration. RENDEZVOUS additions require bootstrap; SCAN additions can use the current operating frequency.
- Three independent nodes tested in both discovery modes and both simulated radio backends; target compilation and RF/mDNS qualification remain pending. See `docs/multi-node-051-rc2.md`.
- Document future passive and distributed spectrum/network survey (`docs/site-survey-roadmap.md`); no survey implementation or RF fix in this release.

# 0.5.1-rc1-fix2 — Select-triggered migration (gateway-only update)

- Selecting a different operating channel starts the existing coordinated migration directly. State publication is not a request; same-channel selection is a no-op, concurrent requests are rejected and failed requests restore the selector.
- The Apply button is no longer generated by default; explicitly configured legacy buttons remain supported. Local TX power retains its separate Apply button.
- No RF protocol, node firmware, channel policy or hardware change. The 869.525 MHz field downlink failure is not resolved by this UI update; see `docs/rf-investigation-869525.md`.
- Multi-node unanimous migration remains a prerequisite for the future multi-node release; this candidate is still single-node only.

# 0.5.1-rc1-fix1 — Field recovery and alternative discovery (hardware candidate)

- Resynchronize channel Select after confirmed/rejected migration or rollback; preserve the verified preference.
- Trial-only RX rejection and ACK TX elapsed-time diagnostics; one idle-radio reconfiguration on the first trial ACK timeout. The reported hardware downlink failure is reproduced in simulation, but its physical cause remains unknown.
- Add optional mutually exclusive `RENDEZVOUS` (default) and `SCAN` discovery modes. SCAN searches the finite allowed channel list on the node while the gateway stays on the verified operating channel, without rendezvous windows. Authenticated mode mismatch rejection; legacy admission disabled in SCAN.
- Recover to the previous operating channel in SCAN; preserve rendezvous recovery and attempt to restore a distinct last verified preference after a failed migration.
- Host regression tests cover both simulated radio backends, lost downlink, UI rollback, scan discovery, channel migration/recovery and reboot. No full target build or RF qualification.
- Advance multi-node registry and unanimous migration transactions ahead of full PHY migration. **Still one node only in this candidate.** See `docs/discovery-modes-and-migration-safety.md`.

# 0.5.1-rc1 — Coordinated frequency migration (hardware candidate)

- Native Select of ten qualified operating frequencies, filtered by installation channel allowlist. Local power controls separated from network migration; unsupported shared PHY controls no longer generated by default.
- Authenticated frequency command, acceptance on old channel, deferred retune, new descriptor and bidirectional verification, bounded trial and autonomous bootstrap recovery.
- Persist verified channel preference, always boot at rendezvous, reapply only after fresh authenticated association. Opportunistic bootstrap listening windows on a single radio.
- Independently enforce the node channel allowlist; non-EU policies default to bootstrap only until additional channels are explicitly allowed. Keep existing conservative power/duty limits across the plan.
- Fix integer diagnostics `delta: 1` to `delta: 0.5` (native ESPHome comparison is strict).
- Host regression and frequency-aware transport simulations pass on both simulated driver paths. No target build or RF qualification. Full modulation migration, separate per-subband budgets, boot announcements and broader channel plans remain deferred. See `docs/channel-migration-051.md`.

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
