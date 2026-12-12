# Discovery modes and migration safety — 0.5.1-rc1-fix1

> Historical release notes. The current migration and discovery behavior is documented in [RC3](unanimous-migration-051-rc3.md).

## Scope and hardware incident

The 0.5.1-rc1 hardware logs (2026-12-12) show that the 869525 kHz trial accepted an authenticated uplink (snapshot 7) after both endpoints changed frequency. The gateway attempted five ACK transmissions, all reporting driver result zero; the node did not accept an ACK. Both endpoints recovered to 868300 kHz and established a fresh session. A second observed trial at 868250 kHz timed out before the initial command receipt. Neither observation establishes the underlying RF or driver cause.

FIX1 adds bounded trial-only receive diagnostics (frame length, RSSI/SNR, session/authentication/format/sequence rejection), ACK TX timing, and a single radio reconfiguration on the first trial ACK timeout if the radio is idle. No packet plaintext, keys or sensor values are logged. This recovery attempt is not a proven physical-radio fix. In ESPHome 2026.11.3 the native synchronous driver waits for DIO1 and reports local completion, not remote delivery. Do not treat result zero as a verified exchange. The proposed channel Select is resynchronized to the actual operating channel on completion or rollback, including a rejected request. The known-good preference is never replaced by an unverified candidate.

## Discovery modes

Set `discovery_mode` under both `lora_api_gateway` and `lora_api_node`; omission selects `RENDEZVOUS`. Both ends must use the same mode, network ID and shared radio key. The mode is local configuration, not an automatically negotiated downgrade.

| Mode | Gateway | Unassociated node |
| --- | --- | --- |
| RENDEZVOUS (default) | Boot on 868300 kHz; when using a different operating channel, open opportunistic bootstrap listening windows | Search on 868300 kHz; acquire a session and receive a coordinated frequency change |
| SCAN | Remain on last verified persisted operating frequency (bootstrap if none); no periodic discovery windows | Try the current channel, then iterate all locally allowed, qualified operating channels until a valid authenticated offer is received |

SCAN requires discovery enabled, a radio_id, and the same configuration on both ends. Legacy unassociated telemetry is not admitted in SCAN mode. A backward-compatible authenticated join extension identifies SCAN and the frequency on which the request/offer/confirm is exchanged; a mismatched mode is rejected even on bootstrap. Existing RENDEZVOUS join frames are unchanged. Older clients cannot use SCAN.

The scan uses the existing finite 10-channel BW125/SF7/CR4/5/P8 plan, filtered by `radio_policy.allowed_operating_channels`. It is not a sweep of every Hz of the RF band and does not change modulation. An unanswered request waits five seconds for its offer, then advances after a short jittered guard. Actual discovery time depends on channel count, interference, occupied airtime budget and retry conditions. All join transmissions use the same durable airtime admission mechanism. A connected node does not scan. A failed trial in SCAN mode returns the gateway to its previous operating channel; the node scans again. In RENDEZVOUS mode rollback first goes to bootstrap, with a one-shot attempt to reapply a distinct previous saved preference after authenticated reassociation. The hardware `sx126x.frequency` remains the bootstrap frequency in YAML.

Example (both endpoints):

```yaml
radio_discovery: true
network_id: home
discovery_mode: SCAN
```

Upgrade both devices on default RENDEZVOUS before enabling SCAN on both. Retain the shared credentials and NVS. A mode mismatch deliberately prevents association; ensure USB access to the node before switching. The radio remains half-duplex in either mode.

## Multi-node requirement (historical FIX1 design; unanimous migration still pending)

FIX1 held exactly one `protocol::Node`, one active/candidate association, one snapshot watermark and a single command/ACK/assembly slot. Merely increasing the array size does not support multiple devices. RC2 introduces a persistent membership registry keyed by full MAC, a node-specific session, replay state, descriptor, reassembly, logical API listener, command state, and independent diagnostics. The physical transmitter, local regulatory/airtime policy and channel scheduler remain shared. Provisioning limits must be explicit, not unbounded allocations on an ESP32.

Network-wide RF configuration is a transaction spanning **every enrolled member**, including temporarily offline nodes. Freeze the membership set for a transaction, and serialize membership changes with migrations. No silent omission of unavailable nodes, no quorum/majority shortcut. If a node cannot prepare, rejects, has incompatible local policy or is offline, abort without changing the operating profile. Administrative removal of a node must be explicit, distinct from migration. The existing per-node power controls remain independent.

Proposed transaction states:

1. PREPARE: send transaction ID, old/new full PHY profile, activation deadline/guard and membership generation; collect authenticated READY or rejection from every member. No retune at this phase.
2. COMMIT/ARM: after unanimous READY, distribute a coordinated future activation; require authenticated armed receipts and cancel/recover if any are absent. Shared radio scheduling must avoid collisions; handle lost final messages explicitly.
3. TRIAL: all participants move to the candidate profile at the agreed activation, exchange authenticated verification traffic. Collect per-node proof on the candidate frequency, not simply local TX success.
4. FINALIZE: only after every member verifies, persist the confirmed profile and transaction generation. A final message can be lost; use durable transaction state and idempotent finalization/recovery, not an assumption of instantaneous distributed atomicity.
5. ABORT/RECOVER: return to last verified profile using the configured discovery mechanism. Do not silently drop members; report the missing/rejecting MACs and reasons. A powered-down participant must be able to recover on boot.

A single-radio network cannot guarantee atomic simultaneous commit under arbitrary RF loss or power failure. The target is safe bounded rollback/reconciliation, not an impossible guarantee of no transient split. Gate SF/BW/CR/preamble changes on this multi-node transaction implementation; include a simulation with at least three independently identified nodes, offline member, rejection, lost prepare/commit/verify/finalize, reboot during each phase, and no cross-node ACK or state leakage. RC2 blocks all multi-member frequency changes and must not be presented as supporting the full transaction contract. See [RC2 limitations](multi-node-051-rc2.md).

## Qualification

Test default mode first at 868500 and then 869525 kHz. Capture both logs from before Apply through verification or recovery. On the tracker look for `Trial RX`, `Trial RX rejected`, `Trial control`, `Trial ACK absent; radio reconfigured`; on the gateway look for `Trial ACK TX ... elapsed ...`. If the tracker reports no `Trial RX`, the callback did not receive a CRC-valid frame; this alone does not distinguish RF loss, PHY CRC rejection or driver IRQ handling. If it reports a rejection, the protocol layer gives the category. A successful migration requires verified traffic and a working Ping on the new channel.

Then, optionally test SCAN by setting it on both ends, with the same allowed operating plan. Change channel, reboot node, reboot gateway; verify the gateway stays on the saved channel, node finds it, and Ping works. Observe the configured airtime budget; do not erase NVS to force a new test.

Host tests exercise the real gateway/node/manager C++ against simulated radios/NVS, including a deliberately lost new-channel ACK, selector rollback, scan discovery without windows, successful migration, scan rollback to the previous operating channel, restart and mode mismatch. They are not a full ESPHome/ESP-IDF compilation or evidence of actual RF recovery success.
