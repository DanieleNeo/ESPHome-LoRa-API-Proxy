# 0.7.0-alpha2 — Remote passive site survey (bounded first increment)

## Scope and qualification boundary

The alpha1 operational-link survey measures authenticated ping/receipt RSSI and SNR in both directions. Alpha2 adds an opt-in, single receive-only sweep at the remote node. It samples absolute RSSI at ten fixed receiver centre frequencies. It is not a continuous spectrum analyser, a packet classifier, an FFT, or an estimate of channel availability over long periods. It does not choose a transmit frequency or modify the committed network PHY. The node returns to the previous operating PHY before sending its report. The native asynchronous driver is explicitly excluded from the scanner until an exclusive radio access interface is available; its normal transport and link survey remain supported. Physical qualification and the real ESPHome build remain pending.

## Configuration

Include `lora_survey_core` in the node's external_components component list in addition to `lora_api_node` and `lora_api_wire`. This is now a shared code dependency, including when passive survey is disabled. No additional SPI device or GPIO component is created. The reference tracker YAML retains the disabled default; enable deliberately:

```yaml
lora_api_node:
  # Merge with the existing node configuration.
  remote_passive_survey:
    busy_gpio: 13
    dio1_gpio: 14
```

The GPIO numbers must match the existing non-inverted internal SX126x BUSY and DIO1 pins, not new pins. Final validation checks these against the declared radio. Authenticated discovery is required. Do not configure another component to own this radio. Gateway YAML and NVS format are unchanged. Upgrade the gateway and all nodes together in the cumulative deployment; do not install intermediate builds.

## Measurement plan

The fixed ordered centre frequencies (kHz) are 868100, 868150, 868200, 868250, 868300, 868350, 868400, 868450, 868500, 869525. This receive-only plan is independent of the local transmit allowlist; it never authorizes TX. The GFSK receive bandwidth is 58.6 kHz, matching the existing shared gateway monitor. At each centre, settle for 2 ms and obtain eight instantaneous RSSI readings separated by approximately 2 ms (plus SPI/BUSY overhead). RSSI samples use the existing shared statistics core. The report stores linear-power mean, peak, the existing lower-envelope percentile statistic (called `floor` in the survey core), and the rounded fraction of samples at or above -95 dBm. The latter is a sampled threshold statistic, not calibrated time occupancy. Adjacent receiver passbands overlap; these are not independent non-overlapping channels. Eight samples are not statistically robust; repeated observations and longer windows belong to the next increment.

The nominal explicit settling/sampling delay is 180 ms. Acquisition has a 500 ms software deadline and individual BUSY waits are bounded to 30 ms; restoration calls the existing native configure path, whose duration is additional and is not included in that acquisition deadline. The current legacy implementation is a short blocking operation in the node's cooperative loop. It can delay other local automations and miss radio messages. Do not enable on nodes requiring hard real-time local control until qualified. A cooperative scan scheduler and asynchronous driver ownership API remain follow-up work.

## Ownership and transport

1. Gateway advertises two diagnostic entities only after an associated node declares capability in its authenticated receipt. Start is admitted only when no existing survey/command session is queued/in flight and the gateway is not migrating, in a discovery window, or in shared monitor mode.
2. An immediate authenticated `PassiveSurvey` operation (25, argument 0) is transmitted via the existing durable airtime and command queue path. Node rejects an unassociated, non-immediate, unverified, busy or migrating request. The receive callback only stages the request and its reserved reply header; the loop performs the scan before other radio tasks. BUSY and DIO1 must be low at acquisition.
3. The scanner uses the existing SPI device, masks IRQ delivery and issues only receive/configuration/read commands. No `SetTx` is issued by the scanner. All scan exits after acquisition attempt native PHY restoration and check LoRa packet type and RX status. A sampling failure with successful restore returns rejection; a restore failure marks the component failed and inhibits transport until reboot. No scan data is sent with an unverified restore.
4. A successful response is encoded inside the existing authenticated receipt, cached under the original immediate-command transaction. A lost receipt causes a retry of the identical cached response, not a second scan. A longer gateway guard/retry interval accounts for the scan and longer reply. The actual report transmission consumes the ordinary persistent airtime budget. If the budget cannot admit a report, no report is transmitted; the gateway eventually reports unconfirmed. This does not guarantee delivery or a pause-free network.

## Wire encoding and Home Assistant

The operation request retains the 20-byte control plaintext. An ordinary 46-byte receipt gets one capability byte (value 1) if the node supports the scanner. A successful scan sets this byte to 3 and appends exactly 40 bytes: ten records of `[mean,peak,floor,occupancy]`. The successful receipt is 87 bytes plaintext / 121 bytes RF with the existing 34-byte overhead, below the 194-byte limit. Attenuation codes represent `-raw/2` dBm; occupancy is 0–100 percent. Reports with bad lengths, flags, inconsistent peak or occupancy, or failure status are rejected. Only the matching authenticated immediate survey receipt can update the report. Existing ordinary receipts without capability remain usable; no new legacy paths are needed. There is no separate report fragmentation, and no new NVS key.

`proxy_passive_start` is the diagnostic Button and `proxy_passive_report` the diagnostic Text Sensor. Full report text is `v1;58.6kHz;8;-95dBm;<gateway-epoch>:<command-sequence>;<80 hexadecimal characters>` in the fixed centre order. `b4b4b464` means all three RSSI statistics are -90 dBm and 100% of the eight samples exceeded threshold. Queued, interrupted, expired, budget denied, rejected or unconfirmed are explicit status strings. The gateway retains the latest report in RAM, not an aggregated history or a custom graphical card. The next increment should store structured observations with timestamps and aggregate them without needing to parse display strings.

## Local testing

`tests/test_passive_survey.cpp` covers request and capability encoding, 87-byte report decoding, bounds and malformed receipts. `tests/sim/transport.cpp` drives the real C++ gateway/node logic over the simulated radio and SPI interface. It checks a successful authenticated sweep, a dropped receipt with exactly one acquisition, the original PHY/LoRa RX restoration, a busy-radio rejection without acquisition, failed sample restoration, failed restore inhibiting transport, and explicit asynchronous exclusion. The simulator does not establish real SPI timing, real RSSI accuracy or actual RF coexistence. See the bundled `tests/host-results.txt` for the executed results.

## Physical qualification

Build with the intended ESPHome version and both component lists; verify capability visibility, measured scan duration, no TX during sweep, restore LoRa reception, retries without re-acquisition, RSSI calibration versus the existing local monitor, partial failures and telemetry recovery. First test on a noncritical tracker, not a real actuator. Record receive bandwidth, power, actual PHY, timestamp, report sequence and raw bins. Validate that the added reply obeys the local duty budget. Test at a slower qualified PHY, two nodes, and short RF outage. Target compilation and physical tests remain pending.
