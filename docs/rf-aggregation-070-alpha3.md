# 0.7.0-alpha3 — Distributed RF Measurement Aggregation

## Scope

This increment builds a bounded gateway-side model of passive RF observations. It does not schedule probes, retune radios, change transmit power, change the air protocol or alter persistent state. The alpha1 link survey remains separate (directional RSSI/SNR and confirmed probe statistics); its values are not mixed with passive energy measurements. The alpha2 node scanner remains opt-in and legacy synchronous-driver only.

## Observation model

`components/lora_api_gateway/rf_aggregation.h` owns a fixed array for eight stable registered node slots and one local gateway source. Each source has a four-observation circular history. An observation contains the canonical 40-byte report and its gateway monotonic receipt/publication time. The newest four observations per source are retained, and observations expire after 900,000 ms (15 minutes). Expiration is serviced from the gateway loop at a one-second cadence, independent of incoming RF. All history is volatile; a gateway restart starts with no measurements. Explicit registry removal clears the associated slot, preventing attribution to a replacement device. A node reboot does not by itself invalidate still-fresh environmental observations from the same registered identity.

Remote ingestion occurs only after successful authenticated receipt decoding, active command correlation, success status, passive-report presence and active association. A duplicate receipt cannot append another report after command completion; a failed/denied/expired command does not create an observation. Measurements are attributed to the stable gateway slot, not a received display name. Age is measured from reception, not a synchronized node acquisition clock; a delayed receipt may describe slightly older conditions.

Local ingestion is opportunistic, not a new scan. The shared gateway monitor imports a completed published frame only when all ten canonical centres are present exactly (no interpolation), GFSK bandwidth is 58.6 kHz, the profile samples eight times per bin, and the occupancy threshold is -95 dBm. Example configuration: start 868100 kHz, end 869525 kHz, step 25 kHz, Balanced profile, 58.6 kHz bandwidth, threshold -95 dBm. Continuous monitoring contributes at most one observation every 30 seconds; the gateway monitor and remote survey still use different sample timing, so the results are indicative, not interchangeable calibrated occupancy measurements. Incomplete frames and incompatible configurations are excluded. Existing exclusive-radio/restoration behaviour is unchanged.

## Aggregation

For each source and channel, compute the arithmetic mean of the reported sampled occupancy and the linear-power mean of the quantized mean RSSI values. Each source then contributes equal weight to the network mean, regardless of report count. The strongest observed peak (minimum unsigned attenuation code) is retained across sources and reports. The worst occupancy metric is the maximum of the **per-source mean** occupancies, not the highest individual sample and not a regulatory duty-cycle measurement. The raw floor field remains in each observation but is not aggregated in this increment.

No measurement is fabricated for a missing source. Fresh observations from a currently offline registered source remain eligible until expiry; the separate online mask makes this explicit. The optional `rf_measurements(now, source_mask)` typed API supports selecting individual sources for subsequent intelligence stages. A network mean across geographical locations is a descriptive statistic, not propagation loss; mobile node history may span different positions. No GPS linkage is implemented. Eight samples are insufficient for robust long-term spectrum occupancy.

## Native API report

Each associated virtual node with link-survey capability advertises a diagnostic text sensor `proxy_rf_network` ("LoRa network RF aggregation"). Every such node receives the same network-wide state; no extra radio traffic is generated. The report is intentionally compact and below Home Assistant's 255-character text-state limit. No custom card is added yet. Existing raw passive and link reports remain available independently.

```
v1;mask=003;registered=03;online=03;n=2;counts=110000000;<80 hex chars>
```

- `mask`: three hexadecimal digits; source bits 0–7 are registry slots 1–8, bit 8 is the local gateway monitor.
- `registered`, `online`: two hexadecimal digits each, remote-slot masks. Online here means an active associated online node.
- `n`: total number of fresh observations included (0–36).
- `counts`: nine decimal single digits (0–4), one per source including gateway last.
- Final field: ten consecutive four-byte channel records, in `OPERATING_CHANNELS` order (868100, 868150, 868200, 868250, 868300, 868350, 868400, 868450, 868500, 869525 kHz). For each record: mean attenuation, peak attenuation, mean sampled occupancy %, worst per-source mean sampled occupancy %. RSSI in dBm is `-raw/2`. With no fresh observations the final field is empty; it is **not** ten zero-valued channels.

Publication is limited to one calculation per second when data, source availability or expiration changes, and unchanged text is not sent again. This adds no protocol messages over LoRa. The fixed observation engine occupies 1,840 bytes on the tested x86-64 ABI, excluding the report strings and temporary calculation stack. ESP32 heap/stack measurements are pending.

## Qualification

See `tests/test_rf_aggregation.cpp`, the passive and multi-node integration scenarios in `tests/sim/transport.cpp`, and `tests/host-results.txt` for observed results. Full ESPHome target build, actual RF measurements, field comparability, and real Home Assistant entity discovery remain pending. No new required YAML settings, no NVS migration, no on-air format change, no automatic channel selection.

## Next

Link Quality Intelligence: qualify link metrics, freshness, delivery/attempt ratios, sample confidence and directional asymmetry before combining them with passive observations in later channel/PHY recommendations. Never treat missing data as an idle channel or an adequate link.
