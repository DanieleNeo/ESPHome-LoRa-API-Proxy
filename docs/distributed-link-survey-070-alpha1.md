# 0.7.0-alpha1 — Distributed link survey (first increment)

## Scope

The first distributed measurement increment measures the operational link in both directions. It does **not** implement remote spectrum sweeps, noise-floor or channel-occupancy measurements. A gateway's local spectrum measurements cannot be used as evidence of the RF environment at a remote node. The next remote-survey increment must design an exclusive RX-only radio lease, bounded scan plan, safe PHY restoration and authenticated report upload; native async driver support must be qualified separately.

## Design

The RC1 authenticated immediate Ping/Receipt exchange already reports node-side RSSI/SNR. The gateway now records the RSSI/SNR of the corresponding authenticated receipt. The per-peer `LinkSurvey` accumulator retains the last report in RAM, with the starting PHY and monotonic start/finish times. This reuses the existing wire format and nonce/sequence/receipt matching, so there is no new RF message type and no changes to node-side measurement or TX behaviour. The report is assembled at the gateway; it is not a separate RF packet. All firmware version strings are updated for this development release.

Only associated, online immediate-command peers can be surveyed. The gateway runs at most one survey at a time; each survey plans five logical probes with at least five seconds between completed attempts, and a 120-second total bound. Ordinary telemetry ACKs, joins and queued ordinary commands take priority before scheduling a new probe; an already in-flight authenticated probe is not preempted by a newly queued command. Each ping uses the existing command retry policy (up to three TX attempts), persistent airtime checks on both ends and existing radio guards. There is no duty-cycle override, autonomous retune or change to the TX policy. Local analyzer ownership, migration, PHY change, disassociation, offline node or timeout interrupts a running survey. Cancellation stops new probes; a frame already admitted to the driver cannot be recalled. The report remains a historical observation until overwritten, forgotten or gateway rebooted, not a live estimate. No new NVS writes beyond existing transport accounting.

## Report semantics

- **Confirmed / sent (planned)**: successful authenticated logical probes / logical probes admitted to TX; planned is always five. TX admission is not proof of actual radiated RF or successful receipt. A local budget failure before TX does not add a sent probe. A partially completed survey can have a smaller denominator than planned.
- **TX**: all admitted gateway probe frames, including retries. Node receipts and unrelated radio traffic are not included.
- **First**: successful probes confirmed after one gateway transmission. A later receipt after retry is not counted as first-attempt success.
- **Paired**: first-attempt confirmations with all four finite measurements; uplink/downlink arithmetic mean in dBm/dB is computed over these pairs only. No means are displayed if there are no paired measurements. A node may cache the receipt on a duplicate request, so excluding retried probes avoids mixing measurements of different attempts. These are sample means of successfully decoded frames, not a noise-floor estimate, a one-way packet-error rate, or calibrated path-loss measurement.
- **PHY**: the starting frequency, SF, bandwidth, CR and preamble; the survey interrupts if the PHY changes while running. Manual power changes between probes can affect results: keep both TX powers fixed during comparative measurement. An interrupted or cancelled report must not be interpreted as a complete measurement.

Five logical probes are only a short diagnostic, not a statistically strong coverage estimate. No automatic periodic probing is enabled. No changes to actuator authorization or local protection mechanisms.

## Native API and operation

Each associated virtual node advertises three additional diagnostics after its authenticated immediate-command capability is established:

| Object ID | Native domain | Action |
|---|---|---|
| `proxy_survey_start` | Button | Start a survey for this peer |
| `proxy_survey_cancel` | Button | Cancel the survey for this peer |
| `proxy_survey_report` | Text sensor | Latest per-peer report |

No new YAML is required. Actual HA entity IDs depend on the registry. A button can reject a request when another survey is active, migration is underway or the peer is unavailable. The virtual node's command status reports rejection. Internal API: `start_link_survey(slot)`, `cancel_link_survey(slot)`, `link_survey(slot)`; slots are zero-based, and the report belongs to the current registered slot identity. Do not retain the pointer past gateway lifetime. The diagnostic IDs are reserved in both catalog validators.

## Qualification

Host unit tests exercise accounting, retries, invalid values, wrap-safe timing and cancellation. The integration simulation uses real gateway/node C++ with simulated SX126x and authenticated frames. It exercises Native API discovery payloads, a lost receipt, paired values, cancellation, local budget failure and unchanged PHY. Two-node integration additionally verifies one active survey at a time, peer isolation and normal command execution. Both simulated backends and the complete C++ host suite exited zero; the new accounting test also passed ASan/UBSan. Static YAML distribution checks passed. Refer to `tests/host-results.txt` for the actual run outcomes. ESPHome target build, actual RSSI/SNR calibration, Home Assistant discovery and RF coexistence remain pending. See the cumulative checklist.

## Follow-up

1. Remote passive spectrum/site scan (bounded radio lease, restore verification, explicit operator consent, async support and authenticated compact result).
2. Structured aggregation by node/PHY/time, with measurement type, freshness, sample counts and uncertainty.
3. Link-quality analysis, recommendations, then guarded automatic adaptation. Per-node credentials remain an open security milestone; the shared network root key is not changed here.
