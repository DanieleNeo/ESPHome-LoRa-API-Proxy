# 0.8.0-alpha14 — Autonomous Device OTA Manager (host increment)

## Scope and trust boundary

The new `DeviceOtaManager<Lifecycle, Radio, Stage, Crypto, Store>` is a local C++ owner that wires the packed staging runtime to the existing device boot lifecycle and installed-report route. It does not yet instantiate a production ESPHome component or enable automatic OTA in a shipped YAML. Its collaborators and restart/health hooks must outlive the radio loop, run in one serialized owner, and supply independently qualified rollback and exclusive flash-writer policy. It never grants receive or activation permission based solely on a radio packet. No new radio operation, codec, cryptographic domain or gateway job format is introduced.

## State and handoff

1. Start with a trusted board, MAC, signing public key and release floor, and fresh boot entropy. Missing, blocked, faulted or armed boot state does not start a receive session. The staging policy uses the greater of the configured floor and the durable stable boot floor.
2. Local code grants a bounded receive lease (positive duration, maximum seven days, chosen airtime mode, explicit activation permission). Seven days is an upper bound, not a recommended duration. No lease is persisted or extended by network packets. A receive-only lease never arms activation. Within the lease, the manager can retry arming after disassociation while no verified candidate has been handed off.
3. Packed staging exposes the exact signed manifest only after `TransferReceiver::finish` has checked the complete reconstructed image hash and the endpoint has not rejected the transfer. Before sending the first VERIFIED response, persist a 200-byte receipt. A failed or ambiguous save suppresses the response and disarms the route; no activation is granted. Repeated FINISH/POLL requests can return VERIFIED from the same route without another receipt write. The activation permit, when allowed, is independent of receipt validity and retains the existing 60 s maximum. Expiring or revoking the permit does not rearm it on a later FINISH, nor does it interrupt VERIFIED retransmission within the receive lease.
4. ACTIVATE is accepted only through the individual authenticated route and exact signed-manifest identity. It is processed outside RX, after TX, normal traffic and migration gates permit. Disarming releases the packed flash lease before calling the boot lifecycle. The Boot Manager independently checks the signed manifest, the durable floor, checkpoint, candidate SHA-256, current boot/partition state, exclusive writer policy and boot selection. Restart is called only on successful persistent selection.
5. A reset destroys the local authorization. A trusted owner may explicitly authorize recovery: load the receipt, check its structure and CRC, then revalidate the installed image (if known), candidate hash, checkpoint, signature, release floor and ownership under the boot lease. No boot partition is selected during this read-only check. The recovery permit has a separate bounded 60 s window; activation revalidates the candidate again. An expired or stale receipt cannot bypass the floor or replace an unrelated checkpoint. If the gateway has not yet observed VERIFIED, reauthorize receiving and replay FINISH rather than treating a receipt as gateway acknowledgement.
6. After candidate boot, the same manager polls the lifecycle even without association. Boot health still requires fresh authenticated gateway evidence and local health inside 180 s. On transition to confirmed, the manager automatically offers the installed-manifest report for at most 120 s. On an already stable startup, it may report the durable installed identity during the same bounded window. Explicit new receive/recovery authorization ends this report route. The gateway still reconciles its own persistent job before CONFIRMED.

## Persistent data

`lap_ota_stage/verified`: 200 bytes, magic LAV1, exact 192-byte signed manifest, CRC32 over first 196 bytes. The CRC is corruption detection, not a signature or authorization. The pre-existing `lap_ota_stage/checkpoint`, `lap_ota_boot/journal` and `lap_ota_job/journal` keep their formats. The verified receipt is written once per new verified manifest; it may be left after confirmation, but recovery rejects it through the durable floor and consumed checkpoint. No per-fragment receipt writes. A successful new verified transfer may replace an old receipt. No automatic NVS reset or eFuse changes.

## Local integration API (illustrative, not a production YAML)

```cpp
// Policy, lifecycle, stage, crypto, store, radio and restart are owned locally.
DeviceOtaManager manager(lifecycle, radio, stage, crypto, receipt_store, restart);
manager.start(policy, now, fresh_boot_challenge);
radio.set_local_boot_tick([&](uint32_t t) { manager.tick(t, trusted_local_health()); });
// Explicit local authorization, separately deciding whether ACTIVATE is allowed.
manager.authorize_receive(now, duration_ms, AirtimeMode::Normal, true);
// After reset or expiry, use explicit recovery only with a verified receipt.
// manager.authorize_recovery(now);
```

The manager is not a public Native API action. No production boot/restart hook or trusted health predicate is provided by this example. Do not copy it into a live deployment without completing the target integration.

## Qualification

- Retain all alpha13 manual radio integration tests, including wrong/unarmed activation and wrong installed report.
- Both real C++ scheduler simulations add a managed path using signed fixture, actual AES-GCM, LZMA/delta, simulated NVS, simulated bootloader and radio. The node receives the manifest from its own staging endpoint, rather than a test fixture passed to the activation callback. A loss of the first verified uplink is injected immediately after the receipt write; retry must preserve the same route and candidate. Pause/resume at 4096 bytes, ordinary command, explicit ACTIVATE, rejoin, local health gate and durable CONFIRMED are covered.
- Isolated ASan/UBSan tests cover bounded receive-only/activation authorization, wrap, retry arming, duplicate receipt writes, failed and ambiguous commits, stale/corrupt receipt, explicit recovery, automatic installed-report expiration. Boot tests exercise independent check_staged gates with real signature verification.
- Physical device and target compilation are not performed; simulated NVS and bootloader cannot establish actual IDF behavior. No ESPHome CLI in the local environment, no target compact SDK source/build. Actual startup wiring, exclusive safe_mode and ESPHome OTA writer policy, LAN ingress/upload, target VFS and FAST profile migration orchestration remain prerequisites. Production activation stays disabled.
