# Network Manager — 0.5.1-rc6

Baseline: 0.5.1-rc5. This is a consolidation candidate, not a fully hardware-qualified stable release. The prior RC4 field logs demonstrated one shared PHY migration on a single node. RC5 combined Apply and SCAN PHY support passed host qualification; complete RC5 hardware qualification has not been independently established by new logs. Update both devices to RC6, preferably starting at the full bootstrap, and retain NVS, YAML and secrets. No mandatory YAML edits. The existing unanimous transaction, staged Apply, member registry, ports, radio policy and profile persistence remain unchanged.

## Authenticated restart hint

After restoring the committed operating PHY and durable gateway boot epoch, an enabled gateway with registered members schedules up to three encrypted/authenticated discovery v3 messages (kind 4, Restart) during the first 30 s. The first is eligible after 500 ms, subsequent attempts at least 4 s apart. Ordinary ACKs, joins and commands have priority; busy radio, an active candidate, a migration, a rendezvous window or an exhausted duty budget defer/suppress the hint. The gateway stops when all registered nodes are online. The frame uses the existing gateway discovery key domain, unique boot epoch and monotonically increasing control sequence. It carries the network identifier and discovery mode, zero target/challenge fields, and the fixed bootstrap description in RENDEZVOUS or current PHY in SCAN. It is not a public network advertisement or a join offer. Existing RC5 nodes ignore the new kind.

A live RC6 node accepts the hint only in an existing association, from its associated gateway MAC, with a strictly newer authenticated boot epoch, matching network/mode and expected profile description. It discards its obsolete session and runs the normal fresh challenge/offer/confirm handshake with per-node jitter. It does not trust a beacon as a new session, accept an unsolicited operational profile, or change the durable migration decision. Old/same epoch, wrong key/MAC/network/mode and malformed messages are ignored. As before, trust is group-key based: a party possessing the shared radio key is inside that trust boundary. Individual peer credentials are future work.

The hint is sent on the restored operating PHY, not on all channels; it is best effort. A node tuned elsewhere, transmitting, asleep or experiencing interference may miss it. In RENDEZVOUS, after detection the node still returns to the fixed bootstrap PHY and must catch a gateway window. In SCAN it first tries the last verified PHY as in RC5. A lost or disabled hint leaves all existing timeout/discovery recovery paths intact. Gateway rollback after a partially committed transaction remains governed by the durable PHY. Optional setting in `lora_api_gateway`:

```yaml
restart_announcements: false  # Default true; disable the optional restart hint.
```

This option does not change ordinary discovery or allow unauthenticated association.

## Airtime ledger and diagnostics

The existing duty policy is unchanged (default conservative total of 36,000 ms per rolling hour for EU868). Every attempted hint is charged with profile-aware accounting before RF transmission. Each device maintains its own ledger. A periodic refresh at most once per minute expires old buckets using elapsed powered-on time and checkpoints a smaller rounded-up durable ceiling when it has fallen by at least 2,000 ms, or reached zero. This also happens when no new transmission is requested. Failed downward writes retain the old, conservative durable debt and retry later. Expiry is still guarded by the qualified 3,604-second window. No credit for time powered off, no reset on retune or reboot, no additional duty allocation or bypass. Upward reservation still precedes every transmission. Previously restored debt may remain for a full guarded hour of uptime. The idle update avoids repeatedly resurrecting expired debt on subsequent restarts after sufficient uptime; a reboot before the checkpoint may still restore a conservative larger debt.

The Radio Manager registers a native diagnostic Text Sensor `LoRa gateway airtime budget`, showing accounted milliseconds used/limit and remaining. It polls every ten seconds and publishes changes only. It reports the gateway, not the remote node's independent budget, and not measured RF occupancy. Optional `lora_radio.airtime_status` name override follows existing text sensor schemas. Tracker airtime telemetry over radio is deferred; the tracker still reports restored debt and exhaustion in its log. This is not a site survey.

## Host evidence and qualification limits

The real project gateway/node code was compiled against the existing simulated radio/NVS and both simulated TX interfaces. The new tests cover no-member/disabled/exhausted-budget/expired announcement admission, rejection of stale/wrong/tampered hints, one- and two-node restart with no forced snapshot, subsequent Ping, manager budget text, idle debt expiry and failed downward NVS write. The two-node scenario detects the restart within 2 simulated seconds; full reassociation took 180/42 simulated seconds for RENDEZVOUS (legacy/async) and 6/16 seconds for SCAN. These are individual deterministic simulation outcomes, not performance guarantees. Existing tests for three-node consensus, rollback, profile apply, both discovery modes and transaction restart pass. The simulator does not model real collisions, physical retuning, ESPHome codegen/IDF or mDNS/Noise connections. See `tests/host-results.txt`.

SF7–9 remains the qualified host range. No increase to SF10–12 is made before hardware timing and fragmentation qualification. No physical RF diagnosis of 869.525 MHz has been established. Spectrum Analyzer/Channel Survey is the next development phase after this candidate. Keep its radio access exclusive; do not issue SPI commands behind ESPHome's driver.

## Hardware checks

1. Compile and flash gateway then tracker with the existing YAML and keep NVS. Check RC6 in both logs and normal telemetry.
2. Verify that staging channel/SF/BW/CR/preamble does not migrate until `LoRa apply network profile`. Test a known working combined profile and Ping.
3. With the tracker powered and associated, restart only the gateway. Look for `Gateway restart announcement radio result 0` and `Authenticated gateway restart: epoch ...; rediscovering`. Measure from gateway boot to association and successful telemetry, not merely receipt of the hint. Repeat on a non-bootstrap PHY and separately in SCAN if available. Missing announcements are possible; previous timeout-based recovery must still work.
4. Check `LoRa gateway airtime budget` and verify normal update as traffic occurs. Do not clear NVS or bypass limits to expedite tests. The checkpoint may be tested with sufficient powered-on idle time.
5. Keep real multi-node and broader PHY tests open. Do not promote this candidate solely on host evidence.
