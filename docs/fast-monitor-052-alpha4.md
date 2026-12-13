# 0.5.2-alpha4 — High Performance Spectrum Analyzer

## Scope and evidence

The shared monitor uses the existing legacy SX126x SPI owner and the existing exclusive radio lease. It does not change the radio transport, the tracker firmware, airtime rules, credentials or NVS format. The experimental RF-BENCH1 button and original benchmark algorithm remain available. Native asynchronous shared radio support and the independent probe's acceleration are deferred.

RF-BENCH1 ran on the user's gateway on 13 December 2026: 28 complete sweeps, 141 bins over 863–870 MHz, 50 kHz step. The original acquisition took 21.727 s. The measured GFSK acquisition times were about 235 ms (1 sample), 408 ms (4), 707 ms (8, 1 ms settling), and 1.74 s (32). These are **benchmark acquisition times**, not measured alpha4 frame rates. Faster GFSK was selected because its relative traces were closer to the conservative GFSK reference than the fast LoRa trace. Neither absolute calibration nor short-signal capture probability has been established.

## Production monitor

- Exclusive RX-only GFSK, STDBY_XOSC, microsecond BUSY polling, bounded high-frequency loop slices (nominal 3 ms, individual hardware operations may exceed a slice). No LoRa TX or airtime reservation while the lease is held. The original PHY is restored and RX plus LoRa packet type checked before releasing the lease. Stop, single sweep, timeout and errors share the restore path; failed restore inhibits transport and retries. Remote nodes may still transmit while the gateway monitors; coordinated remote silence is not implemented.
- Four profiles: Ultra Fast (1 sample, 300 us settle), Fast (4, 300 us), Balanced (8, 1000 us, default), Precision (32, 300 us); all use 200 us spacing. The 39/117.3/234.3 kHz GFSK bandwidth options are experimental and use at least 1000 us settling. Only 58.6 kHz was exercised in the field benchmark. GFSK bandwidth codes follow the [Semtech SX126x driver](https://github.com/Lora-net/sx126x_driver/blob/master/src/sx126x.h).
- A fixed linear-power lookup table and bounded stack sort replace per-bin pow/log and heap copying. Mean is still calculated in linear power, then quantized to half-dB attenuation. P10 approximation, peak and occupancy definitions are unchanged. Ultra Fast has only one sample per bin; its mean/peak/floor coincide and occupancy is binary per sweep. Precision is not a calibrated measurement.
- Continuous acquisition is not delayed by a sweep pause. The latest complete frame is buffered separately, published outside the acquisition slice at an upper rate limit (default 2 FPS, range 1–5). It may skip intermediate frames. No new frame is emitted just to fill the limit; the rate can be lower than the cap. Acquisition continues between publications. API state publication can still cost CPU time. No dedicated streaming socket or background worker is introduced.
- Session Max Hold is accumulated across **all complete sweeps**, including ones not published. It is not stored in flash and resets at next Start. Six existing chunks preserve the original frame encoding. Two optional hold chunks contain 72 one-byte half-dB codes each (same boot/sequence/frequency/step/count header, hex payload), coherent with the last published frame. The card validates the frame IDs and range before accepting Max Hold. Clearing browser history clears waterfall only with authoritative hold enabled. Last published data may remain visible after Stop; a final unpublished frame is not guaranteed to be delivered.
- Native configuration entities are editable only while Operational/idle. Invalid draft ranges can be edited but cannot be started. Units are kHz; aligned endpoints; 25–500 kHz step; up to 144 points (full 7 MHz at 25 kHz is not supported by this format). Configuration changes are volatile and reset to YAML values on reboot. Presets govern sampling timing: no arbitrary microsecond timing controls are exposed yet.

## Installation (gateway only)

Apply the incremental patch over **0.5.2-rf-bench1**. Existing alpha3/bench YAML is accepted; preserve Wi-Fi/API/OTA/secrets and NVS. The old `samples_per_bin`, `settle_ms`, `sample_spacing_ms` and `sweep_pause_ms` keys are accepted for backward compatibility but no longer control production acquisition. `bandwidth_khz` maps old LoRa 31.25/62.5/125/250 kHz values to nearest supported GFSK options 39/58.6/117.3/234.3 kHz; an explicit `gfsk_bandwidth_khz` overrides it. The benchmark remains fixed independent of these settings. Recommended optional block values:

```yaml
  profile: Balanced
  gfsk_bandwidth_khz: '58.6'
  publication_fps: 2
```

The native transport and Radio Manager continue reporting alpha3 since their source and protocol were not changed. The shared survey reports alpha4. Tracker needs no rebuild if already on alpha1-fix1 or later compatible transport.

Copy `frontend/lora-survey-card.js` to `/config/www/lora-survey-card.js`; change the resource to `/local/lora-survey-card.js?v=4` and refresh the browser. The previous Lovelace configuration continues to work, but add `hold_entities` and `performance` from `frontend/gateway-survey-card.yaml` for gateway-side Max Hold and acquisition diagnostics. Use `frontend/gateway-survey-controls.yaml` as an optional second card. Verify actual entity IDs. Display zoom crops already acquired data; to make a faster narrower sweep change the acquisition frequency controls while stopped. Received FPS estimates browser-side coherent-frame arrival rate; gateway performance shows acquired/published counts and last acquisition time.

To avoid Recorder load, merge the following into the existing Recorder configuration (do not duplicate the `recorder:` key). Use actual entity IDs and preserve prior exclusions:

```yaml
recorder:
  exclude:
    entity_globs:
      - sensor.loragw866_lora_survey_chunk_*
      - sensor.loragw866_lora_survey_hold_*
    entities:
      - sensor.loragw866_lora_survey_status
      - sensor.loragw866_lora_survey_performance
```

This reduces historical database writes, not live API traffic. If debugging creates excess logging traffic, reduce logging verbosity after qualification. History/waterfall is retained in browser RAM, not Recorder.

## Qualification

Host regression includes 1000 complete 141-bin GFSK sweeps, frame throttling, a peak in skipped frames, runtime validation and controls locked during monitor, four profiles and bandwidths, error handling, restored LoRa and unchanged NVS/TX counts. This is a deterministic mocked radio/clock, not performance or RF qualification. The original benchmark and standalone probe regression remain. The lookup implementation is compared with the reference across 10,000 random bins and all one-sample codes, with a tolerance of one half-dB code for mean and exact other fields. JS tests check chunk and hold coherence. Full ESPHome target build and real RF/Lovelace speed and 1000 consecutive sweeps on physical hardware remain open. No driver replacement or Spectral Scan RAM patch. The 869.525 MHz issue and protocol-aware Site Survey remain unresolved.

Suggested field test: start Balanced at 58.6 kHz / 2 FPS, observe performance and actual browser rate for a minute, Stop and verify LoRa telemetry/Ping. Repeat Fast and Ultra Fast, then 869400–869650 kHz at 25 kHz step. For a 1000-sweep hardware run increase timeout while idle (up to 1800 s), track acquisition count, then Stop. Watch Wi-Fi/API responsiveness and compare against a known RF signal or SDR before claiming calibrated measurements.

## UI1 frontend overlay

For the unified card and updated resource path, see [Spectrum UI1](spectrum-ui-alpha4-ui1.md). No firmware rebuild is required. The old separate controls card is retained as a legacy example.
