# 0.7.0-RC1 — Network Consolidation

## Scope and implementation

- Manual and adaptive coordinated migrations now share a conservative wrap-safe lease reserve (`migration_time_available`), measured from entry into COMMIT. Before persisting a candidate, the gateway requires the full nominal finalization phase to fit in the earliest possible member lease. No lease extension is introduced. Admission also rejects an active link survey or a failed/missing radio.
- Authenticated RX at the node checks committed trial expiry before consulting `SessionGuard` and its cached receipt. An expired session cannot accept a delayed VERIFY or FINALIZE, nor replay a cached success. Rediscovery starts on expiry. This closes the boundary between the radio callback and the next loop-based expiry check.
- The gateway's persisted decision remains authoritative: before commit failure recover previous PHY; after durable decision reconcile missing FINALIZE on the new PHY. The node does not persist the transient trial in NVS.
- No RF wire layout, new NVS key, YAML requirement or autonomous adaptation. No files need removal. Update all participants together at the later cumulative deployment.

## Local qualification

The three main suites completed with exit zero. The added two-node scenarios inject a failure in the durable preference `nvs_set_u32` only (not the general airtime or replay store), an expired committed lease exactly before authenticated VERIFY RX, and an expired lease before FINALIZE RX after durable gateway commit. The tests verify old-profile recovery for the first two, new-profile reconciliation for the third, and both members online after rediscovery. Fault injection models a failed preference write, not power-loss atomicity of a physical flash chip. Manual migration is refused while a survey is running.

An eight-node SCAN test enrolls eight separate identities/NVS namespaces; performs a manual migration to SF9; gathers five paired first-attempt samples per member; then requests an adaptive SF8 trial. It verifies 16 VERIFY commands before the durable decision, successful finalization, and the same operating PHY for all eight radios. Simulated duration: 35,800 ms (legacy) and 46,310 ms (async). The test intentionally uses a 3,600,000 ms/h simulated test ceiling, not ordinary operational duty-cycle settings. This does not measure real collisions, packet capture, calibrated RF, ESP32 memory, actual duty-cycle feasibility, or physical driver timing. Existing reboot-before/after-commit cases remain in both regression suites. See `tests/host-results.txt` for logs. The new acceptance helper was also run under ASan/UBSan.

## Security review and open work

`discovery.h` derives direction-specific discovery keys from a common root and sender MAC, then derives per-association data/up/down keys from the shared root, both MACs and epoch/sequence challenges. AES-GCM and replay protection provide session separation against outsiders; this is **not isolation against a compromised enrolled node holding the root**. Individual root credentials, explicit provisioning/allowlist, key rotation/revocation and individually authenticated restart hints remain open. No new credential implementation is claimed. Preserve keys and epoch NVS on deployment; if epoch storage must be erased, rotate the associated keys before transmitting. Do not equate transport authentication with signed firmware authorization. Review credential isolation and signed update manifests before production OTA.

Outstanding: continuous TX adaptation and gateway power adjustment; autonomous initiation and hysteresis; BW/CR optimization; asynchronous passive spectrum scanner; empirical multi-node collision/load and actual target qualification. Do not treat STOP over radio as an emergency stop. Enable optional trials only on noncritical test equipment.

## OTA entry criteria

See [OTA feasibility](ota-feasibility-080.md). The next stage is signed manifest design and bounded resumable transfer with fault injection, not production flash programming. A 1 MiB illustrative uncompressed payload at SF9/BW125 costs approximately 1.811 h data TX airtime (181.137 h at a long-run 1% budget equivalent), before OTA metadata/receipts/retries. Measure the actual firmware size and compression ratio and retain the durable budget. No OTA code, ESP32 boot changes or flash writing are included in this RC.

## Distribution

Last user-confirmed hardware baseline remains 0.6.0-alpha8. All subsequent releases are local candidates. ESPHome is not installed here, so target build, actual hardware and HA validation remain pending. The user need not install any intermediate release. A later cumulative package will be generated from the confirmed installed baseline; no GitHub write has been performed.
