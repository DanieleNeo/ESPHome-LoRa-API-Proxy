# 0.3.0 Gateway radio control

> Current release: [RC5 unified network profile](network-manager-051-rc5.md).

> For the current channel controls, see [0.5.1-rc3 unanimous migration](unanimous-migration-051-rc3.md). For the 0.4.1 policy and configurable TX limits, see [Immediate commands and RF policy](immediate-commands.md). The description below is the original 0.3.0 design.

## Scope

Optional `lora_radio` manages the gateway's native SX126x driver (ESPHome 2026.11.2). It references the existing radio ID; bootstrap YAML still contains the original operating parameters. Future versions will move bootstrap into a dedicated radio component and add a full network manager. The tracker firmware and wire bytes are unchanged. This is not a coordinated retune, not a radio join and not multi-node support. The gateway still has a single assembly/listener/node slot. No new RF transmission is introduced.

## YAML

Add `lora_radio` to the gateway external component list and the following block:

```yaml
lora_radio:
  id: radio_manager
  radio_id: sx1262_hw
  max_tx_power: 10
```

The native `sx126x` YAML must retain 868.3 MHz, BW125, SF7, CR4/5, preamble 8, sync 0x1424, variable length, CRC, RX start and initial TX power 10 dBm. The final schema rejects differing shared bootstrap values. The controller applies any lower configured cap after the driver starts. The firmware in this release never transmits from the gateway. The cap is conducted power, not an ERP limit; it does not replace checking antenna gain/loss or applicable national rules. No radio duty-cycle manager yet; this controller adds no transmissions.

The component generates six Number entities, two Buttons and two TextSensors at compile time. Their names can be overridden by optional nested entity configs (e.g. `tx_power: {name: "Gateway TX power"}`). The ESPHome entity registry is not being extended at runtime. Separate virtual RSSI/SNR entities are appended when a node snapshot is accepted. `Registered nodes` counts the in-RAM registry, not persistent enrollments. `Online nodes` is based on the existing expiry timer. The legacy `tracker_online()`, `rssi()` and `snr()` methods still work with old YAML; the standalone example no longer creates specialized physical-gateway entities. HA may retain the old entities as unavailable; clean them up only after confirming the new ones.

## Control semantics

- Numbers stage a proposed profile. They do not retune the gateway or send any command to the tracker.
- Proposed frequency: 868.1, 868.3 or 868.5 MHz. BW125 or BW250; BW250 only fits the center frequency in this deliberately narrow subset. SF7–12, CR denominator 5–8, preamble 8–32. The validator rejects combinations crossing the selected band's nominal boundaries. This is a conservative qualification subset, not a general EU868 regulatory engine.
- Proposed local TX power: -3 to configured maximum, at most 10 dBm. Save applies this one setting via the native driver's `set_pa_power` and `configure`. The driver reinitializes the radio and resumes RX; a packet may be missed during that interval. No change to tracker power.
- Save stores the versioned proposed profile in NVS and applies only local TX power. Shared proposed parameters stay pending even after reboot. The active profile text is a software record, not RF measurement. If native reconfiguration marks the driver failed, the controller reports failure; Wi-Fi/OTA are independent.
- Restore defaults stages and saves the original shared parameters and capped default power. Use this to clear a pending profile. Erasing NVS is not required.
- Until coordinated migration exists, do not add another automation that reconfigures the radio independently.

## Qualification

1. Compile gateway with ESPHome 2026.11.2; preserve current Wi-Fi, API and OTA credentials and fallback addressing. Do not update the tracker. If necessary use the existing 0.2.0 Git tag to return to the known configuration.
2. Confirm native API TCP 6053, virtual API 6054 and mDNS. Wait for a complete authenticated snapshot, typically within 180 seconds. On the tracker integration check the two new diagnostic entities (RSSI/SNR are uplink measurements from the final received fragment, not downlink).
3. Check `Registered nodes=1`, `Online nodes=1` and existing API sessions. Check `LoRa active profile` reflects the bootstrap.
4. Change proposed frequency to 868.5 MHz with BW125. Press save. Confirm status says shared profile awaits coordinated migration; active frequency remains 868.3 and tracker continues updating.
5. Set proposed local TX power to 8 dBm and save. Expect the active profile to report 8 dBm; verify continued RX, normal API/OTA. This checks software reconfiguration, not measured RF output; the gateway does not transmit yet.
6. Reboot gateway; verify the pending proposal and local TX power are restored, the bootstrap shared profile remains unchanged, and tracker reconnects. Restore profile defaults and verify again.
7. Check tracker offline after 420 seconds without a valid snapshot; API availability and online count follow the existing timeout.

Tests run on a host compiler cover bounds, storage encoding/decoding, local-only application and failure with a fake backend, virtual diagnostic keys and expiry, existing API/codec/mDNS logic. The embedded NVS adapter, ESPHome code generation and SX126x reconfiguration are not target-qualified by host tests.


## 0.6.0-alpha2 extension

In 0.6.0-alpha2 an explicit LABORATORY policy defaults to the bandwidth-guarded 25 kHz grid across 863–870 MHz; EU868 and LICENSED retain the previous channel plans. Use the existing staged Apply for unanimous migration. See [laboratory channel plan](typed-entities-060-alpha2.md) before deployment.
