# 0.6.0-RC1 — Architectural consolidation

## Scope and status

This is a locally qualified development candidate based on 0.6.0-alpha15. It is not a stable release and has not been installed in the user's repository or target hardware. Last confirmed physical baseline is alpha8. Alpha9 download/application remains to be confirmed at cumulative delivery; alpha10 and subsequent candidates have not been downloaded by the user. No intermediate installation is required. Backward compatibility is not a design constraint; this candidate does not change RF byte layouts or NVS record layout because there was no measured benefit from doing so in this intervention.

## Findings and changes

1. `Assembly::accept` marks a message finished before validation/persistence. If listener creation or snapshot replay watermark persistence fails, the gateway now resets only the uncommitted reassembly state (`retry_uncommitted`), retains the MAC/epoch/sequence replay floor and never publishes or acknowledges that failed acceptance. A retransmission of that sequence may be reassembled and committed. Other validation failures still do not publish state. Committed snapshots retain the existing duplicate-response behavior.
2. Incomplete assemblies previously retained vector capacity until subsequent traffic. The gateway now calls `release_expired` in its normal loop; it releases the payload buffer without resetting the replay floor. Same-sequence retries remain possible via the existing expiry/restart logic. The RF hold rules and maximum frame timing remain unchanged.
3. `reserve_epoch` sets the output to zero on any failure, only exposing a new epoch after successful NVS commit. Exhaustion stops reservation. Watermark admission rejects zero boot/sequence independently of the parser. The airtime ledger already fails closed on write/commit failures; this is explicitly tested.
4. Strict authenticated association is now the default at the ESPHome schema and in all reference gateway YAML files (including local, survey and optional package variants). Node discovery is already enabled in the reference examples. Existing local YAML with an explicit false must be updated deliberately. The direct non-associated path remains available through an explicit configuration for isolated development/diagnostic tests; it is not the recommended deployment profile. The synchronous SX126x backend remains because it is an operational driver, not a wire compatibility shim. No removal of older numeric catalog codecs or diagnostic code is claimed.
5. Current deployment and protocol summaries distinguish present behavior from historical formats. The RC version string is reported by node, gateway, virtual Native API and radio component.

## Reproducible tests

- `python tests/run_host_tests.py` — existing C++ codec, entity, policy-related and golden-wire regressions; new RC1 test included. For this build, the previous host runner finished before the new test registration and the new test was compiled and run separately with the same warning/optimization flags.
- `python tests/run_transport_sim.py --backend legacy` and `--backend async` — final full end-to-end simulation both exit zero. The new recovery case injects one failed snapshot watermark write, checks that the previously published state remains unchanged, and verifies retry. It then executes 30 forced update cycles with configured 20% random frame loss, 90 seconds of complete link outage and 180 seconds allowed for recovery. Each run reported 34 injected drops, final temperature-independent test sensor value 99, associated gateway/node, and simulated time 1,221,500 ms. This is a fixed-seed synthetic scenario, not an RF loss guarantee, and does not assert delivery of every intermediate telemetry value.
- `tests/test_rc1.cpp` — staged NVS mock with open/write/commit failure injection, epoch exhaustion, replay after simulated restart, timeout reclamation and `millis()` wrap, plus 8,000 messages in eight independent reassembly contexts with randomized 1–8 fragments, order, loss and duplicates. 14,178 fragment drops and 18,638 duplicates; each message reconstructed byte-identically once. This test is at the reassembly layer, not a simulation of eight concurrent physical transceivers. Also run with ASan and UBSan.
- Distribution static YAML checks, Python policy and airtime portability tests, RF benchmark parser, node optional-domain host syntax, simulated survey driver, JS card tests. See `tests/host-results.txt` for outputs. These are not ESPHome validation or target compilation.

## Security boundaries and remaining limitations

- Strict association uses per-session keys derived from the shared configured RF root. A compromised shared root can impersonate network devices; individual device credentials are a planned improvement. Do not erase NVS boot epochs while reusing RF keys. No audit of every cryptographic dependency is claimed.
- The simulated radio does not model actual interference, capture effects, driver timing or the LAN Noise handshake. ESPHome/ESP-IDF compilation, physical airtime, heap/flash and Home Assistant interoperability remain unverified for this candidate.
- Long-duration physical soak, gateway and node reboot under live RF conditions, eight physical peers, physical timing/limits and the remaining Climate options, writable Text, Water Heater and other entity families are outstanding.
- Remote STOP is not an emergency stop; local safety interlocks and local regulation remain mandatory.

## Cumulative installation (later)

Use the actual user-side baseline to produce one cumulative patch and verify exact full-tree equivalence. Upgrade gateway and every node in one maintenance session; do not assume mixed firmware works. Check `require_association: true` and `radio_discovery: true`, retain RF policy, keys, NVS and hardware settings. Never erase epoch records under unchanged keys. Start with virtual actuators. See `hardware-qualification-060.md`. No installation or download is requested now.

## Next development milestone

0.7.0 distributed site survey and adaptive network. Start with authenticated bounded scan reports and passive coordinated measurement windows; recommendations precede any automatic PHY change. Existing unanimous migration and policy constraints remain authoritative. Per-node credentials and scalable scheduling should be considered before exposing automatic adaptation. No automatic channel/power change is included in RC1.
