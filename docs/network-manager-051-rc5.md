# Network Manager consolidation — 0.5.1-rc5

## Upgrade and hardware status

Baseline: 0.5.1-rc4. User's gateway and tracker logs confirm a successful full PHY transaction at 22:45 on 2026-12-12: PREPARE 497 ms, COMMIT 678 ms, VERIFY 687 ms, FINALIZE 864 ms, subsequent telemetry acknowledged and Ping confirmed in 682 ms. All four operations succeeded on the first attempt. The earlier proposal logs show SF9/BW250/CR4/6/P12; the final log segment does not independently print every active PHY field. This qualifies one migration on a single-node network, not every combination, reboot with changed PHY, multi-node RF or SCAN PHY behavior. Both devices should be upgraded to RC5. Prefer returning to the complete bootstrap first if the current network is operating on a different profile. Keep the existing radio YAML, NVS, Wi-Fi, OTA, API and radio secrets. No mandatory YAML edits. Do not clear the persistent airtime ledger to expedite testing.

## Unified Apply

All shared RF settings are now a single editable draft: channel, bandwidth, SF, coding-rate denominator and preamble. A Select or Number change does not send an RF command, configure the radio, or persist the proposal. The default **LoRa apply network profile** button submits the complete draft as one existing unanimous transaction. The old optional YAML key `apply_modulation` remains accepted (only the default visible name changes); an explicitly declared legacy `apply_channel` is an alias for the same full Apply. If Home Assistant retains the old entity ID or an unavailable old button, check the device's current entity list and update automations manually; custom name overrides remain respected.

- Invalid frequency/BW combinations and SCAN catalog violations are visible as proposal errors. Apply rejects these before retuning. A locally rejected draft remains editable, for example to correct BW; it does not change the active or saved network. A transaction that actually started freezes the entire requested PHY, blocks subsequent shared edits, and synchronizes every shared field to the actual profile after success or rollback.
- Applying an unchanged network profile is a no-op, without RF transmission or NVS write by the Apply itself. The gateway may still carry normal background radio traffic.
- `LoRa return to bootstrap channel` explicitly submits the complete bootstrap as a single transaction. Power remains a separate local setting, controlled by `LoRa apply local TX power` (or its existing per-node command). It is not a shared PHY parameter and is not included in the network Apply.
- The existing membership rule applies: all registered nodes, including offline ones, are counted; missing or incompatible peers block migration. The existing pre-/post-durable-decision recovery semantics are unchanged.

## SCAN modulation catalog

RENDEZVOUS (default) supports all RC4-qualified combinations and uses its fixed complete bootstrap listening windows. SCAN stays on the gateway's actual operating PHY, with no discovery windows. A searching node tries the finite cross-product of locally permitted channels and the configured modulation presets, skipping invalid occupied widths. The SCAN marker and full PHY fields are authenticated in all join messages. Each node checks its local allowlist and catalog in PREPARE and COMMIT. A successful shared migration thus requires the candidate to be accepted by every member. A node with a mismatched catalog cannot discover a PHY it does not permit; configure compatible lists before deployment.

| Preset | SF | BW kHz | CR | Preamble |
| --- | --- | --- | --- | --- |
| SF7_BW125_CR45_P8 | 7 | 125 | 4/5 | 8 |
| SF8_BW125_CR45_P8 | 8 | 125 | 4/5 | 8 |
| SF9_BW125_CR45_P8 | 9 | 125 | 4/5 | 8 |
| SF9_BW250_CR46_P12 | 9 | 250 | 4/6 | 12 |

Default: all four presets (37 admissible frequency/PHY combinations with the default EU868 channel list: three sets of ten BW125 channels plus seven BW250 channels). An optional subset reduces search time. The bootstrap preset is mandatory. The default applies only to SCAN; RENDEZVOUS can use the full qualified PHY set independently of this catalog. In existing `radio_policy` blocks on both ends (and the gateway's shared `lora_radio` policy anchor), optionally add:

```yaml
scan_modulations:
  - SF7_BW125_CR45_P8
  - SF8_BW125_CR45_P8
```

This example restricts SCAN to SF7 and SF8 with the remaining settings fixed. `allowed_operating_channels` further restricts search. Keep the two discovery modes consistent on all devices. Before changing mode or narrowing the allowlist, return to a common bootstrap profile and update all devices; otherwise some nodes may no longer locate the network. The old fixed-modulation SCAN frames remain compatible, but a pre-RC5 SCAN client cannot discover non-default modulation. No automatic downgrade from SCAN to RENDEZVOUS or vice versa.

Recovery prioritizes the last verified PHY retained in RAM with two additional jittered attempts before continuing the catalog sweep. A cold boot begins at bootstrap. Search duration can reach several minutes with the full catalog, and may be longer with collisions or exhausted airtime. The gateway never scans when in SCAN mode. The shared budget still accounts for every attempted join. No implicit increase of transmit power, no duty-cycle reset, no new licensed authorization. A cold search is not an RF spectrum analyzer.

## Qualification boundary

The existing SF7–9 / BW125–250 / CR4/5–4/8 / P8–32 qualification bounds remain. For 194-byte frames with BW125, CR4/8, P32, explicit header, CRC, standard low-data-rate optimization, the formula plus 10 ms margin gives 1634 ms at SF9, 2929 ms at SF10, 6503 ms at SF11 and 11684 ms at SF12. SF10 is potentially within the legacy driver's nominal 4 s timeout for this frame length but needs timing and duty-budget qualification. SF11–12 exceed it at the worst case and require changes in packetization and/or the driver; current packed tokens also need extension above SF10. No new SF support in RC5. Do not treat these calculations as measured RF time. The 869.525 MHz field anomaly remains open; the future site survey should address it. Faster authenticated gateway reboot announcements are still planned, not implemented in RC5.

## Test on hardware

1. Compile gateway and tracker using existing ESPHome 2026.11.3 configuration. Confirm `0.5.1-rc5` in both logs and keep NVS.
2. In RENDEZVOUS, stage 868.400 MHz, SF8, BW125, CR4/5, P8. Verify active PHY unchanged and no migration until Apply. Press **LoRa apply network profile** once. Check all four confirmations, active PHY, full `Network profile finalized` line on the node, Ping and telemetry.
3. Return to full bootstrap; try another qualified PHY if airtime permits. Reboot tracker and gateway separately while on a non-default profile; confirm reassociation and saved profile.
4. Check an invalid proposed pair (869.525 MHz with BW250): no migration. Correct the draft or return to bootstrap. Verify that local power still has its own Apply.
5. Optional SCAN test: first return to bootstrap; configure both ends with SCAN and the two-preset subset above, then migrate to SF8/BW125 and an allowed frequency. Restart the tracker and verify that it scans the configured combinations and finds the network without gateway discovery windows. Test the gateway restart separately. Test multi-node hardware when available.

Host qualification includes real project C++ over simulated radio/NVS and both simulated TX interfaces. The simulator does not reproduce physical interference, ESPHome codegen/IDF builds, real SPI retune latency, physical NVS wear or mDNS/Noise TCP connections. See `tests/host-results.txt` for actual host test output.
