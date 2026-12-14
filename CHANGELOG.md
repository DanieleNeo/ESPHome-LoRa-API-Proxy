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
