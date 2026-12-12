# 0.5.2-alpha1: airtime recovery, laboratory override and passive survey

**Alpha1-FIX1:** explicit `std::min<uint32_t>` resolves the Xtensa compiler error at `durable_transport.h:56`. No behavior changes. Rebuild both endpoints. The portability regression is a host test, not an ESPHome target build.

## Field observation and compatibility

RC6 field logs showed the tracker restoring 36,000 ms of airtime debt at cold boot and the gateway opening repeated RENDEZVOUS windows without receiving a request. The gateway had ~22.3 seconds of remaining budget. This is consistent with the tracker scheduler suppressing discovery TX. The gateway's persisted SF8 and node's bootstrap SF7 are intentional in RENDEZVOUS. The eventual field recovery after debt expiration has not yet been confirmed.

Update the gateway first, then all nodes. No required edits to the existing proxy/tracker YAML, credentials, membership, ports or NVS. A new gateway accepts legacy 29-byte and 33-byte receipts; new nodes send 46-byte receipts, which old gateways do not decode. Retain all durable state; do not erase NVS. The 1% default and qualified PHY range remain unchanged. The update itself reboots the node and therefore restarts the conservative aging of any restored debt. If currently saturated, allow recovery before updating.

## Rolling airtime and diagnostics

- The normal telemetry ceiling is 90% of the configured rolling-hour budget; discovery, initial descriptor/association, receipts and commands may use the remaining budget. This is a soft partition inside the hard limit, not extra RF airtime. Control traffic can still exhaust it. Gateway restart hints use the telemetry ceiling; other gateway traffic is control traffic. No per-sub-band accounting in this alpha.
- Airtime admission continues to reserve a durable upper bound before TX. TX failures are conservatively charged. Unknown off-time is not credited. A reboot restores the recorded ceiling as one recent debt bucket. The 4-second guard remains. If the restored debt is full, wait approximately 3604 seconds of continuous uptime; do not repeatedly restart. This is intentionally conservative and may overestimate actual RF occupancy.
- Discovery emits a rate-limited (once per minute while blocked) warning including used/limit milliseconds and the estimated wait for its current frame. The gateway status adds the normal/effective limit, override state and estimated wait for a 54-byte control frame. Wait estimates are scheduler estimates, not link guarantees; NVS errors or a configured limit smaller than the frame cost can still prevent TX.
- New virtual diagnostics: `LoRa airtime used`, `LoRa airtime limit`, `LoRa airtime estimated wait`, `LoRa laboratory override active` (0/1). Samples arrive in authenticated receipts, before the receipt itself is charged. Estimated wait refers to an 80-byte control receipt at the current PHY, not necessarily a telemetry frame. They are last-reported values, expire after seven minutes and are unavailable without a working link. An exhausted disconnected node cannot report its current budget over LoRa. Inspect USB logs.
- New receipt extension: after the existing 33 bytes, one flag byte (bit 0 laboratory opt-in, bit 1 override active), little-endian uint32 used ms, effective limit ms, estimated wait seconds. Total 46-byte plaintext, 80-byte protected radio frame. Older 29/33-byte receipts remain accepted by the gateway. New operation 14 carries 0/1 and uses the existing authenticated immediate-command/session guard. Repeated commands retain their existing replay behavior.

## Controlled laboratory only

Only use the following feature with a conducted RF path with appropriate attenuation/termination, or a suitably shielded test setup. It is not a permission to exceed field emission limits. The existing outdoor installation must retain its EU868 policy. Ordinary operation does not require the opt-in below.

For an isolated test configuration, set `profile: LABORATORY` and `allow_lab_airtime_override: true` on the gateway (same radio_policy in lora_radio and lora_api_gateway) and each participating test node. Keep the normal cap, for example `duty_cycle_percent: 1`, if you want to test the temporary override itself. Other qualified operating channels must be explicitly permitted when needed. The firmware and configuration validation reject the opt-in outside LABORATORY. TX power and other policy checks remain in force.

Two explicitly named buttons, `LoRa enable laboratory airtime override` and `LoRa disable laboratory airtime override`, appear for opted-in laboratory devices (gateway native API and associated node virtual API). A deliberate activation raises the scheduler ceiling to 3,600,000 ms/hour for at most 30 minutes. It is not unlimited airtime, does not alter RF power, and does not clear or stop the persistent ledger. Override is off after reboot, or when manually disabled. If normal budget is already exceeded, disabling may prevent the node from transmitting its confirmation; the gateway reports an unconfirmed command and cached diagnostics can remain stale. Re-enable only under the controlled test conditions. If a tracker is already disconnected, a remote button cannot reach it: an explicitly configured local physical test button can call `id(radio_node).set_airtime_override(true);` in its on_press lambda. Use a verified free GPIO on the test board; no pin is assigned by this release. No automatic activation on boot is included. A separate local action can call the same method with false.

## Standalone receive-only probe

`components/lora_survey` owns a dedicated SX126x through SPI. It does not import the API proxy or issue TX, PA, continuous wave or CAD-to-TX opcodes. Configuration deliberately rejects co-location with the native sx126x or transport components on the same ESPHome device in this alpha. This avoids concurrent radio ownership and keeps existing remote gateways untouched. Do not flash the survey onto the operational gateway. A separate board is ideal; temporarily repurposing the tracker requires restoring its normal firmware afterwards. There is no requirement to do so now.

Use `survey.yaml` (Git) or `survey.local.yaml` (local repository). The reference pins and TCXO voltage match the previous ESP32-S3/SX1262 example; verify the specific board and RX switch configuration. The sample uses the existing secret names and a distinct device hostname. It starts idle. Start/Stop native buttons control repeated sweeps; stop puts the chip in standby. BUSY timeout or invalid RX status stops the scan and asserts reset. The code uses the SX126x GetRssiInst opcode 0x15, continuous RX and image calibration for 863–870 MHz. The sample is 863–870 MHz, 50 kHz step (141 bins), 62.5 kHz receive bandwidth, 8 samples/bin, 15 ms settling, 10 ms spacing and a one-second pause. A full sweep takes at least about 13–14 seconds including the pause, depending on scheduler and retune latency. Configure a narrower range/step for a focused survey; at most 144 bins are supported. Step size is not resolution bandwidth. Receiver response, antenna, calibration and short bursts limit quantitative interpretation.

Each bin carries linear-power mean converted to dBm, peak, approximate P10 of RSSI, and percentage of samples at or above the configured absolute threshold (default -95 dBm). This is a sampled occupancy estimate, not a regulatory duty-cycle measurement. The RSSI scale is the radio's uncalibrated 0.5 dB scale, not a laboratory spectrum analyzer. No IQ acquisition or simultaneous full-band coverage; signals between samples may be missed. Protocol classification, CAD, shared radio scheduling and distributed survey are not yet implemented.

The six text entities carry `boot:sequence:first_khz:step_khz:count:hex` with up to 24 bins per chunk. Four bytes per bin: unsigned half-dB attenuation for mean/peak/P10, then occupancy percent. Empty tail chunks still carry the frame identifier. Every chunk fits within HA's 255-character state limit. The card rejects mixed boot/sequence/plan, invalid data and incomplete chunks. These states can change frequently; excluding chunk entities from HA Recorder is recommended unless the stored data is needed.

## Lovelace card

Copy `frontend/lora-survey-card.js` to `/config/www/lora-survey-card.js`, then register `/local/lora-survey-card.js` as a JavaScript module in Dashboard Resources. Use a manual card:

```yaml
type: custom:lora-survey-card
entities:
  - sensor.lorasurvey866_lora_survey_chunk_1
  - sensor.lorasurvey866_lora_survey_chunk_2
  - sensor.lorasurvey866_lora_survey_chunk_3
  - sensor.lorasurvey866_lora_survey_chunk_4
  - sensor.lorasurvey866_lora_survey_chunk_5
  - sensor.lorasurvey866_lora_survey_chunk_6
status: sensor.lorasurvey866_lora_survey_status
start: button.lorasurvey866_lora_survey_start
stop: button.lorasurvey866_lora_survey_stop
```

Home Assistant text sensor entity IDs normally use the `sensor` domain. Replace the illustrative IDs above with the actual IDs in your HA installation; ESPHome integration naming can differ. The card uses the six ordered chunk IDs, optional status and start/stop button IDs. It provides Average/Peak/P10/Max Hold/Occupancy, a rolling 60-sweep peak waterfall in browser memory, reset history and CSV of the last complete sweep. History is session-local, not a persistence service. It has not been tested inside an actual HA dashboard yet.

## Qualification

Host C++ codec, policy and actual gateway/node simulator regressions (legacy synchronous and mocked native async) plus new full-debt recovery, explicit lab admission, control reserve, expiry, NVS failure, override persistence/default-off, remote enable/disable, and diagnostics. Survey math and simulated SPI scanner tests, TX opcode refusal, malformed status and BUSY timeout. JS parser test validates coherent frames. No complete ESPHome/ESP-IDF compilation, physical RF or live Lovelace test was performed here. The standalone survey driver is an alpha and should first be tested on a noncritical board. Multi-node hardware and 869.525 MHz field investigation are still open. The next survey iteration can qualify physical RSSI readings against an SDR or known signal, then implement controlled shared-radio scheduling and network protocol identification.

References for the new independent receive-only implementation:
- Semtech SX126x driver, command and status definitions: https://github.com/Lora-net/sx126x_driver/blob/master/src/sx126x.c
- ESPHome SPI external component architecture: https://developers.esphome.io/architecture/components/spi/

**Alpha2 update:** shared gateway scanning is now available; see [shared survey guide](shared-survey-052-alpha2.md). Add `lora_survey_core` to the independent probe's explicit component allowlist when upgrading to alpha2.
