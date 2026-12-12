# 0.5.2-alpha2 — Shared gateway spectrum survey

Historical release: alpha3 supersedes Hybrid with exclusive Monitor mode. See [current guide](monitor-mode-052-alpha3.md).

## Scope and upgrade

The optional `lora_gateway_survey` component uses the existing gateway SX126x and ESP32. No extra board, RF device, SPI client, or RF pin configuration is required. The independent `lora_survey` probe remains supported. The shared path is experimental and supported only on the legacy synchronous SX126x backend (the deployment's ESPHome 2026.11.3). The future async driver is deliberately disabled for shared scanning; its normal gateway transport is unchanged. No OTA, Wi-Fi, API encryption, radio keys, wire format, policy or NVS changes. The node stays at alpha1-fix1; updating it is unnecessary if already on that release. A gateway previously running RC6 or earlier must first have a compatible alpha1-fix1 node, since alpha1 extended radio receipts.

## Install on the existing gateway

Merge these additions into your real `loragw866.yaml`; do not overwrite local Wi-Fi/AP, IP, OTA, encryption or secrets. `proxy.survey.yaml` and `proxy.survey.local.yaml` are full examples. The native `sx126x` and its `on_packet` handler remain unchanged. Append `lora_gateway_survey` and `lora_survey_core` to the external component allowlist:

```yaml
components: [lora_api_gateway, lora_api_wire, lora_radio, lora_gateway_survey, lora_survey_core]
```

```yaml
lora_gateway_survey:
  id: rf_survey
  gateway_id: virtual_gateway
  busy_gpio: 13
  dio1_gpio: 14
  start_khz: 863000
  end_khz: 870000
  step_khz: 50
  bandwidth_khz: '62_5'
  samples_per_bin: 8
  settle_ms: 15
  sample_spacing_ms: 10
  sweep_pause_ms: 1500
  threshold_dbm: -95
  chunks:
    - name: LoRa survey chunk 1
    - name: LoRa survey chunk 2
    - name: LoRa survey chunk 3
    - name: LoRa survey chunk 4
    - name: LoRa survey chunk 5
    - name: LoRa survey chunk 6
```

BUSY and DIO1 are numeric references to the already-configured non-inverted internal GPIOs, not extra pin declarations. The schema checks that they match the native radio. Do not configure `lora_survey` on the same board. In the independent probe's old YAML, append `lora_survey_core` to `components: [lora_survey, lora_survey_core]` to load the common header. The ordinary proxy/tracker YAML remains valid. Rebuild only the gateway after applying the alpha1-fix1-to-alpha2 patch; keep NVS.

## Operational modes

* Gateway: default on every boot; stop button returns to this mode. No survey RF activity occurs unless explicitly requested.
* Hybrid (`LoRa survey start`): repeat sweeps, with radio leases targeting at most 750 ms of scanning (plus driver and scheduler latency), at least 1500 ms of normal gateway operation between slices. Preserve completed bins across leases, discard any partially collected bin. Wait for radio/queue/candidate/transaction/discovery availability before acquiring a lease. An arriving LAN command causes the current slice to end early; the command then runs through the ordinary scheduler. A pending migration or local power change is rejected if the lease is currently held; stop the survey before attempting network reconfiguration. Restart hints and rendezvous windows are not transmitted during a lease.
* Single sweep (`LoRa survey single sweep`): one exclusive sweep, automatically returns to gateway mode on completion. The scan is aborted at a 20 s scheduling deadline (plus bounded driver/scheduler overhead) or on a queued command; no partial sweep is published. If the full 141-bin plan cannot finish in that time on real hardware, use Hybrid or narrow the span. Stop cancels either mode. Start requests while already running are ignored; stop before changing mode.

With default plan (141 bins; 8 samples at 10 ms spacing and 15 ms settling), the uninterrupted sampling minimum is about 13–14 s, excluding scheduling, SPI and reset overhead. The full hybrid sweep can take a minute or longer; no hard upper bound while the gateway has traffic. Because the transceiver is half duplex, packets arriving while tuned away are not received. Hybrid reduces interruption; it cannot guarantee no missed uplinks/joins. A single sweep may trigger normal retry/rediscovery if a node transmits at the same time. There is NO coordinated network pause, timeout extension, continuous exclusive mode or distribution to remote nodes in this alpha. Those require a later authenticated protocol extension. Prefer Hybrid for normal connected operation.

## Shared resource ownership and restoration

Gateway grants one software lease only while its current radio state is quiescent, with no pending command, response, active join, restart announcement or migration. The existing gateway LAN loop continues (including Wi-Fi, API clients, mDNS and airtime checkpointing); all radio scheduling and packet decoding is excluded while owned. The legacy native radio's public SPI client is reused: enter standby, mask radio IRQ routing, clear IRQs, configure RX modulation, then tune and sample using GetRssiInst. Native DIO1 is kept low by IRQ masking, so the legacy driver loop does not consume scan packets. Already-pending BUSY/DIO1 prevents acquisition. No new SPI device, no native driver fork, no raw TX opcode; commands are restricted to an RX-only allowlist. The native driver still owns its cached operational configuration and is restored using its existing configure path. No scan frequency or mode is stored in NVS and no survey TX is charged to airtime because the survey does not transmit.

Restore after every slice, Stop, completion, timeout or scan fault: reconfigure the full active network PHY using the gateway/native driver (including the existing local power and board parameters), verify a valid RSSI response in RX mode, then unblock the radio scheduler. A failed restore retains the lease, inhibits protocol TX, exposes a clear diagnostic and retries every five seconds. If the underlying native radio is marked failed or the hardware stays faulty, automatic recovery may not be possible; the gateway remains accessible over its native network interface for a remote firmware update or restart if those subsystems remain healthy. This is not a guarantee of physical recovery from a hardware fault. The legacy driver itself resets the SX126x on `configure`, and BUSY timeout/driver failure can prolong a slice. No physical RF measurements or target compile are available here. Do not use any other automation to manipulate/transmit through the SX126x directly while shared scanning is enabled.

## Home Assistant card

Replace `/config/www/lora-survey-card.js` with the alpha2 file. In Dashboard Resources set `/local/lora-survey-card.js?v=2` (JavaScript module), refresh the browser. Use manual card configuration (actual IDs may differ):

```yaml
type: custom:lora-survey-card
entities:
  - sensor.loragw866_lora_survey_chunk_1
  - sensor.loragw866_lora_survey_chunk_2
  - sensor.loragw866_lora_survey_chunk_3
  - sensor.loragw866_lora_survey_chunk_4
  - sensor.loragw866_lora_survey_chunk_5
  - sensor.loragw866_lora_survey_chunk_6
status: sensor.loragw866_lora_survey_status
start: button.loragw866_lora_survey_start
single: button.loragw866_lora_survey_single_sweep
stop: button.loragw866_lora_survey_stop
```

The `single` button is optional; the independent probe remains compatible with its original card config. Statistics/chunk format remains unchanged. The UI shows progress/status before the first coherent frame, the latest complete spectrum, peak waterfall, max hold, occupancy and CSV export. Exclude chunks from Recorder if history is not needed. RSSI sweep is not a calibrated simultaneous spectrum analyzer; samples are taken sequentially, and Hybrid pauses lengthen the measurement interval. Strong signals can appear across nearby bins due to receiver bandwidth. No protocol identification, CAD, remote survey or automatic channel recommendations are introduced.

## Qualification

Host tests compile the actual gateway and shared survey component with mocked SPI, GPIO, time, NVS and RF. Tests cover no automatic start, DIO gating, exclusive leases, TX opcode exclusion, exact chunks, stop, migration and power guards, simulated read/restore errors, fail-closed BUSY and bounded single sweep, hybrid multi-slice completion, associated node command preemption, and restoration of the committed non-bootstrap PHY and NVS preference. Existing transport regression runs in both backend simulations, and async shared acquisition is rejected. Standalone probe and JS decoder/service wiring also pass. See `tests/host-results.txt`. ESPHome target configuration validation, Xtensa compilation, real SPI/IRQ behavior, RF capture and HA browser rendering remain unqualified. First test on the existing gateway: verify boot and normal Ping/telemetry; start Hybrid; wait for a complete sweep; Stop; verify Ping, telemetry and active profile. Then try Single sweep. Do not start a survey during an OTA update.

Driver interfaces examined (ESPHome 2026.11.2 published source, close to the user's 2026.11.3 baseline):
- https://api-docs.esphome.io/sx126x_8h_source
- https://api-docs.esphome.io/sx126x_8cpp_source
- https://api-docs.esphome.io/spi_8h_source
