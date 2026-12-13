# RF-BENCH 1 — shared SX126x feasibility experiment

**Baseline:** 0.5.2-alpha3 (ESPHome 2026.11.3 / ESP-IDF, native legacy SX126x). This is an experimental overlay, not alpha4 and not a production replacement driver. The ordinary spectrum Monitor and card, radio protocol, policy, NVS, tracker, Wi-Fi/API/OTA configuration are unchanged. Only the shared survey component is instrumented. The future async-native driver remains deliberately unsupported by the shared survey.

## Run on the existing gateway

1. Apply the incremental archive over alpha3, publish to your test Git ref, and rebuild/OTA **only the gateway**, using the current YAML. `lora_gateway_survey` now creates a native `LoRa RF benchmark` button by default. No extra radio, no YAML edits, no card update or tracker reflash. Keep the existing ESPHome version; do not upgrade to the new async driver for this experiment.
2. Open the ESPHome live gateway logs at INFO or DEBUG before starting. Ensure the ordinary spectrum Monitor is stopped and no migration/command is in flight. Optional: switch off the remote tracker during this experiment, or accept its own airtime consumption while it attempts to reconnect. No LoRa network command is required to start the benchmark. A powered-off tracker does not age its persisted airtime debt.
3. Press **LoRa RF benchmark** in the gateway's HA device page (not the spectrum card). The status indicates the active case and repetition. Keep the logs open. Save all lines between `RF_BENCH_BEGIN` and `RF_BENCH_END`, including any errors. The test automatically exits at completion or at a fixed 180-second safety deadline; the ordinary Monitor timeout does not change this limit. Partial results are valid as measurements of completed cases; do not infer missing cases. Stop can be used at any point through the existing `LoRa survey stop` button. The Wi-Fi API is still intended to respond; the 3 ms work-slice target is not a hard bound if SPI/BUSY or restoration stalls.
4. Check `RF_BENCH_END reason=complete restore_ok=1`, then check the active profile in HA and perform Ping once the tracker is online again. If the result is `restore_ok=0`, leave Wi-Fi available and observe the existing recovery status. A failed restore retains the lease and blocks gateway radio transmission; native radio errors may require a reboot. Do not clear NVS or raise regulatory limits. Return to the alpha3 archive / Git revision if needed.

## Fixed comparison plan

All cases use 863–870 MHz inclusive, 50 kHz steps, 141 bins. They do not use the current survey sample/settle/spacing settings. The occupancy threshold is inherited from the ordinary survey. LoRa uses SF7, BW62.5 kHz and CR4/5. GFSK uses BW58.6 kHz, nominal 20 kbit/s, 5 kHz deviation, continuous RX. GFSK is used as an energy detector, not as a packet decoder. The radio is exclusively leased, the DIO interrupt routing is masked, and only RX/standby/configuration/read commands are allowed. The cached operational PHY is restored by the native driver's full configure/reset and checked for RX plus LoRa packet type before release. No LoRa TX or airtime reservations are introduced by the experiment. Remote nodes are not coordinated by this test.

| Case | Loop | BUSY polling | Standby | Modem | Samples | Settle (us) | Spacing (us) | Repeats |
|---|---|---|---|---|---:|---:|---:|---:|
| LORA_BASE_RC | Normal | 1 ms | RC | LoRa | 8 | 15000 | 10000 | 1 |
| LORA_HF_RC_MS | Fast | 1 ms | RC | LoRa | 8 | 15000 | 10000 | 1 |
| LORA_HF_RC | Fast | 10 us | RC | LoRa | 8 | 15000 | 10000 | 1 |
| LORA_HF_XOSC | Fast | 10 us | XOSC | LoRa | 8 | 15000 | 10000 | 1 |
| LORA_FAST_XOSC | Fast | 10 us | XOSC | LoRa | 8 | 1000 | 200 | 3 |
| GFSK_XOSC_1 | Fast | 10 us | XOSC | GFSK | 1 | 300 | 200 | 3 |
| GFSK_XOSC_4 | Fast | 10 us | XOSC | GFSK | 4 | 300 | 200 | 3 |
| GFSK_XOSC_8 | Fast | 10 us | XOSC | GFSK | 8 | 300 | 200 | 3 |
| GFSK_XOSC_16 | Fast | 10 us | XOSC | GFSK | 16 | 300 | 200 | 3 |
| GFSK_XOSC_32 | Fast | 10 us | XOSC | GFSK | 32 | 300 | 200 | 3 |
| GFSK_SETTLE_8 | Fast | 10 us | XOSC | GFSK | 8 | 1000 | 200 | 3 |
| GFSK_REF_8 | Fast | 10 us | XOSC | GFSK | 8 | 3000 | 1000 | 3 |

28 sweeps. The baseline uses the ordinary loop and the same nominal delays as alpha3, but microsecond timing instrumentation and a separate state machine, so it is a controlled approximation, not the identical legacy code path. The first four cases isolate scheduler, BUSY polling and standby mode in that order. The fast LoRa case changes settle/spacing. GFSK and LoRa bandwidths are similar, not identical. The one-sample case measures a speed floor; it cannot characterize noise distribution or channel occupancy reliably.

The high-frequency loop requester is active only during fast acquisitions; it is released during paced report output and when ending or aborting. No dedicated FreeRTOS task or second SPI client. A normal work slice targets 3 ms and short intra-slice delays are at most 1 ms. BUSY has a 30 ms timeout per wait, so SPI/restore errors can exceed that target. The test is not a watchdog or real-time scheduling qualification.

## Measurement definitions

`esp_timer_get_time()` measures elapsed microseconds. The result excludes per-case modem setup, status publication and the subsequent paced log reporting. It includes retunes, settling, sampling, statistics and scheduling gaps. Between bins the nominal sample spacing is retained, matching the alpha3 scan structure. No per-sample logging. The instrumentation adds measurable overhead, especially to very short SPI calls; interpret values as end-to-end software observations rather than silicon timing specifications.

- `busy_wait`: time spent inside readiness checks, including software polling/check overhead; not a scope measurement of BUSY pulses.
- `spi_frame`: CS enable, byte transfers and disable; excludes pre/post BUSY waits.
- `standby`, `clear_irq`, `frequency`, `set_rx`: command wall time including readiness waits; `rssi_read`: read including pre-BUSY.
- `retune`: all four retune commands; `bin`: start of retune to last sample and statistics; `statistics`: aggregation time.
- `actual_settle`: completion of RX command/readiness to first RSSI read start; `sample_spacing`: previous read completion to next read start (not start-to-start interval).
- `loop_slice`, `loop_gap`: observed acquisition callback duration and gaps. These are scheduling indicators, not CPU utilization or API latency guarantees.
- `heap_free`: ESP-IDF free heap snapshot. Not a peak memory measurement.
- `RF_BENCH_TRACE`: six coherent chunks for each sweep. They are logged, not published into the normal card, to avoid mixing incompatible measurement profiles. `RF_BENCH_REPORT` includes deliberately paced logging; it is not the normal HA frame transfer latency.
- `RF_BENCH_END`: reason, immediate restoration result and wall time. If an acquisition was blocked before any lease was obtained, `restore_ok=1` simply means there was nothing to restore.

## Analysis

Run `python tools/analyze_rf_bench.py "gateway.log"` using Python 3.8+ (standard library). Each session yields `summary.csv`, `runs.csv`, `metrics.csv`, `traces.csv` and, when available, `relative_rssi.csv`. Missing records are counted and incoherent traces discarded. The summary uses median/min/max for each case. Its FPS is acquisition-only, not a measured browser refresh rate. Repeated GFSK traces can be compared with the slower GFSK reference, but this is relative repeatability under changing RF conditions, not absolute accuracy. For true settling/accuracy qualification use a stable, known RF source, preferably via a suitable attenuated conducted connection or calibrated reference receiver. Do not overdrive the radio input. A narrow-band continuous signal and noise-only reference are useful. Compare at the same frequency and equivalent bandwidth. A sequential swept receiver cannot see all frequencies at once; fast RSSI reads may be correlated and brief transmissions may be missed.

## Decision gates

- Fast acquisition <=500 ms, Balanced <=1 s over 141 bins are **targets**, not proven numbers. Look at median and worst repetitions, actual settle/spacing, retune and loop gaps. If fast samples differ materially from the reference, use longer settling or sampling and retest. One sample is not a qualified Balanced mode.
- If SPI/BUSY/TCXO dominates, consider changes to retune commands or HAL. If scheduling dominates, consider a bounded radio worker or further cooperative scheduling. The next decision must follow measured data.
- The current phase tests direct SPI through the existing ESPHome owner, not a Semtech or RadioLib integration. No Spectral Scan RAM patch is loaded. A/B benchmarking alternative drivers, calibrated RSSI, actual CPU use, native API latency, sustained card FPS and 1,000-sweep qualification are deferred until the initial measurements are available. No driver replacement decision has been made.

Reference implementations (consulted for opcode/parameter encoding and native restore): [Semtech SX126x driver](https://github.com/Lora-net/sx126x_driver), [Semtech Spectrum Display](https://github.com/Lora-net/SWSD003/tree/master/sx126x/apps/spectrum_display), [ESPHome 2026.11.3 SX126x](https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/sx126x/sx126x.cpp), [ESPHome advanced component topics](https://developers.esphome.io/architecture/components/advanced/).
