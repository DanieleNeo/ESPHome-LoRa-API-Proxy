# Channel & PHY Recommendation — 0.7.0-alpha5

## Scope
Read-only gateway decision support. `proxy_rf_recommendation` is a native diagnostic Text Sensor shared across virtual devices with survey capability. It does not enqueue a command, retune, schedule a survey, or change power. No RF packet, YAML or NVS layout change. Keep the existing unanimous migration mechanism for separately authorized trials.

## Evidence and admission
The engine uses the alpha3 RF aggregation and alpha4 link evidence. All registered members must be associated and online, and the gateway must not be in a migration, local survey or discovery window. The active PHY and each candidate must pass the gateway's existing `profile_allowed()` predicate (channel plan, bandwidth edges, maximum frame airtime and configured SCAN catalog where applicable). This is not proof of each node's individual channel policy or permission to transmit. The existing migration admission and durable airtime budgets remain authoritative.

The RF result is cached until its inputs or membership change, with expiry serviced once per second. The recommendation is updated every second, even when only the link evidence or current PHY changes. Empty or expired observations are not interpreted as zero occupancy. No additional polling is performed.

## Frequency trial
Require fresh RF observations from every registered peer and the local gateway. Compare only the ten canonical sweep centres, with the current modulation unchanged. Nominal GFSK receive passbands of 58.6 kHz must continuously cover the proposed LoRa bandwidth, including the current channel. For every overlapping bin, take the maximum of the worst-source occupancy and separately the maximum of the network-mean occupancy. This is a conservative screening heuristic; it is not an integrated wideband interference measurement. In particular a 125 kHz profile at 869.525 MHz has only one narrow sampled bin and cannot be ranked. A trial requires at least 25 percentage points improvement in worst sampled occupancy and no worsening of the maximum network-mean occupancy. Ties are resolved by lower worst occupancy, then lower mean, then fixed channel order. If nothing meets the criteria, hold.

## Modulation trial
Require a completed and fresh survey at the current PHY on every registered node, with all five probes confirmed on the first attempt, all five paired samples valid, no retries and finite directional margins. The same evidence requirement also gates a frequency trial. Only one SF decrement at unchanged frequency, BW, CR and preamble is evaluated. Require at least 6 dB projected worst-direction margin after the 2.5 dB typical threshold change, and reduced modeled airtime at both 64 and 194 RF bytes. If not admitted by the current SCAN catalog or the PHY validator, hold. The 6 dB reserve and 25 percentage-point threshold are engineering defaults, not calibrated guarantees. SF6 is not proposed from SF7 when the existing preamble is too short. No BW/CR changes or more robust PHY are proposed by this first increment.

Example from the C++ test (synthetic): SF9 BW125 CR4/5 P8, 868.300 MHz, worst sampled occupancy 75%, alternate 868.150 MHz 0%; worst current margin 12 dB, projected SF8 margin 9.5 dB. Model for 194 bytes: 995 -> 554 ms (44.3% reduction). These are separate trials and must not be combined using stale evidence from the original profile. They are not actual spectrum observations or frequencies recommended for a deployment. Airtime includes the existing model margin, not ACKs/retries or scheduling delays.

## Limitations
Five successful probe exchanges yield only a 56.6% lower endpoint of the two-sided Wilson 95% interval, assuming independent trials. Failed or missing observations, mobile-node motion, correlated fading, differences between scanners, and unmeasured interferers can invalidate predictions. TX power is not yet attached to survey evidence; repeat a survey with fixed power before trial. RF observations use their existing 15-minute TTL and equal source weights, not synchronized scans. The report is intentionally advisory; it cannot authorize automatic adaptation. Per-node policy, actual subband power, duty-cycle and link performance must be checked before manual migration. No ESP32 target or physical tests are claimed.

## Reproduction
`g++ -std=c++17 -Wall -Wextra -Werror -O2 tests/test_channel_recommendation.cpp -o /tmp/test_rec && /tmp/test_rec`

`python tests/run_host_tests.py`; `python tests/run_transport_sim.py --backend legacy`; `python tests/run_transport_sim.py --backend async`.
