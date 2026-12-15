# 0.7.0-alpha6 — Adaptive TX power: evidence and bounded trials

## Scope
This is the first power-control increment, not a closed-loop permanent power controller. It adds direction-specific proposals and an explicitly requested temporary uplink trial on one opt-in node. The gateway downlink proposal is diagnostic only. It never writes a new permanent power setting automatically. Hardware build, calibration and live RF/HA qualification remain pending.

## Evidence and policy
`LinkSurvey` records the configured gateway power known from successful local radio-manager configuration and the node power carried in authenticated first-attempt receipts. Unknown gateway power prevents power proposals. The power values are settings, not measured conducted RF power or EIRP. A detected power change or mixed settings invalidates link evidence; existing PHY/session/freshness checks also apply. A network gateway proposal requires every registered member online and every member's downlink evidence to qualify. The node proposal uses its own uplink margin and remains independent of other members' margins. During a known trial, channel/PHY proposals and conflicting gateway radio operations are inhibited.

A proposal needs five paired first-attempt successes, no retry and finite margins. For a reduction of 2 dB, the relevant observed minimum margin must be at least 10 dB, leaving an estimated 8 dB reserve relative to the typical SNR threshold. This is a linear link-budget heuristic, not a guarantee of success. With five independent successful probes, the Wilson 95% lower bound is only 56.6%; radio losses may also be correlated. Revalidate under actual traffic and at different positions before any permanent adjustment. No bandwidth, frequency, SF or CR change is made during a trial.

## Operational trial
Set on a noncritical node only:

```yaml
lora_api_node:
  adaptive_power_trial: true
```

Default is false. Authenticated discovery is required. The existing gateway `lora_radio` manager reports its successfully applied setting. Without it (or another verified observation source) the power recommendation holds. Run a normal link survey, then press `proxy_power_trial` if a candidate is available. `proxy_power_recommendation` is a native text sensor; it lists observed node/gateway settings, a candidate node reduction and a common gateway candidate when all links qualify. The button is advertised only for a node that reports capability. No new frontend card is included.

Operation 26 is distinct from persistent Power. Existing authenticated command sequencing, budget, retry and identity guards apply. Local node policy requires a 1–2 dB reduction in -3 dBm to local effective cap, verified association, idle transport, no pending receipt, migration or passive survey, and a 300 s minimum interval between starts. The gateway chooses 2 dB, at most one known trial at a time. A duplicate cached response does not extend the lease. A lease is nominally 180 s from application. Restore the original power at the first safe radio opportunity after expiry, or earlier on loss of verified association; normal in-flight transmission cannot be preempted. No downlink command is needed to restore. The node clears cached receipts advertising the expired power and schedules a fresh descriptor. A driver failure fails closed; restart restores the existing persistent baseline. A reboot during a trial reloads normal settings, since no trial data is persisted. Ordinary telemetry and actuator commands retain the existing transport priority; interval, persistent power and conflicting RF operations are rejected at the node while active. No NVS settings write is done by the trial itself (normal security/airtime persistence still occurs).

The gateway reports the last authenticated trial state, not a continuously measured status. A lost report can make the displayed state stale. The temporary power may impair communication during the lease. The rollback is cooperative and not a real-time guarantee if the device or radio is hung. These restrictions are intentional: no automatic repeat or sustained reduction until physical qualification, more reliable evidence and a commit/rollback policy. A 2 dB reduction corresponds to ~37% lower nominal RF output power, not 37% lower current or total node energy; only physical measurements establish energy savings.

## Wire and qualification
20-byte control plaintext, operation 26 and signed power target; snapshot-bound operation rejected. Receipt flags byte 33, bits 2 and 3, with no added length. Same NVS schema and ordinary command layout. Update all participants together; no mixed-version support commitment.

Host tests cover recommendation direction, power consistency, confidence guards, lease bounds, cooldown, timer rollover and wire flags; integration tests use actual gateway/node C++ and mocked radio/NVS. Physical SX126x reconfiguration timing, rollback latency, actual output power, multi-node coexistence and power consumption remain to be measured. See the cumulative hardware checklist. No automatic downlink or permanent closed-loop adjustment is included in alpha6.
