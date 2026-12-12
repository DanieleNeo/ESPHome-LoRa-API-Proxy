# 0.5.1-rc1 — Coordinated frequency migration

> Historical release notes. The current migration and discovery behavior is documented in [RC3](unanimous-migration-051-rc3.md).

## Scope and rollout

This candidate changes the actual radio frequency of both endpoints; it does not yet migrate bandwidth, spreading factor, coding rate or preamble. Both endpoints must run this release before requesting a channel change. The bootstrap YAML remains 868.300 MHz, SF7, BW125, CR4/5, preamble 8, sync word 0x1424. No Wi-Fi, OTA, GPIO, secret, entity identity or node telemetry change is required. Upgrade gateway first, node second, retain NVS. A new gateway still accepts a 0.5.0 node on bootstrap; such a node cannot perform the new command.

Link `lora_radio.gateway_id: virtual_gateway` to the gateway instance. The manager and gateway must share the same `radio_id` and RF policy. The native Select `LoRa proposed operating channel` replaces the old default frequency Number. The old shared modulation controls are no longer created by default (legacy explicit overrides are accepted but do not change the PHY). Local TX power has its own Apply button; from FIX2 the channel Select requests coordinated migration directly. The existing active profile text reports the operating channel, not the temporary listening frequency during a discovery window. Migration status shows preparation, retune, verification, rejection or recovery. The selected option is a candidate until bidirectional verification succeeds; selection triggers the transaction, not a local retune. A rejected or failed transaction restores the selector. The legacy Apply button is optional. `LoRa return to bootstrap channel` performs a coordinated move and saves bootstrap as the preference on success.

## Qualified channel plan

The predefined options are 868.100–868.500 MHz in 50 kHz steps, plus 869.525 MHz. These are candidate center frequencies, not mutually non-overlapping channels or an automatic spectrum scan. All use the original BW125/SF7 PHY. EU868 uses the same conservative local power cap and shared rolling-hour budget (at most 1%) on all channels. The 869.525 MHz option is in the 869.4–869.65 MHz SRD subband; this release deliberately does not increase its power or airtime budget. See Commission Implementing Decision (EU) 2025/105, bands 48 and 54: https://eur-lex.europa.eu/eli/dec_impl/2025/105/oj/eng . Check national rules, antenna gain, equipment conformity and applicable authorizations before transmission.

Optional `radio_policy.allowed_operating_channels` is a list of integer kHz values, selected from the qualified plan and including 868300. EU868 defaults to all ten; LICENSED and LABORATORY default to bootstrap only until explicitly configured. For example:

```yaml
radio_policy:
  # Keep the other installation-specific RF fields.
  profile: EU868
  allowed_operating_channels: [868300, 868500, 869525]
```

The gateway Select lists locally permitted options. The remote node independently rejects any channel outside its own allowlist. Licensing is not an exemption from authorization requirements. No unrestricted tuning range is implemented in this candidate.

## Transaction and recovery

1. The gateway requires an authenticated associated node with immediate control support and an empty command queue. It sends a session-encrypted `Frequency` operation (value: integer kHz), on the old channel.
2. The node checks local permission, current association and radio transaction state. It acknowledges acceptance on the old channel, then schedules retune after TX completion plus a guard interval. The gateway schedules its retune only after that authenticated receipt. No new radio operation is started inside the receive callback.
3. The node sends a fresh full descriptor on the candidate channel. A valid snapshot ACK verifies the new link to the node. Its receipt verifies the link to the gateway. The gateway then saves the preferred channel to NVS. The usual periodic telemetry and immediate commands resume.
4. A missing command receipt or missing verification expires the 30-second trial. Both endpoints recover on the common bootstrap, renew their session and exchange a new full descriptor. If only one peer saw the final ACK, the other may recover later through the normal snapshot/ACK timeout. Recovery is eventual, not atomic or guaranteed in the presence of radio faults or exhausted airtime budget. Previous preference is not overwritten by a failed trial. Automatic retries of a failed migration are disabled until another boot or explicit request.
5. After a successful move, the gateway temporarily listens at bootstrap for 2.5 seconds after approximately 17 seconds of operating-channel time, only when idle. An authenticated pending join can extend the window up to its existing 10-second candidate timeout. For the single-node migration path, a completed authenticated join renews that node session; an unconfirmed request cannot commit a new session. The gateway can then retry the saved preferred channel once. A queued command can close an otherwise empty discovery window early. Half-duplex conflicts and missed packets remain possible.
6. Both endpoints always start physically at bootstrap after reboot. The gateway reads the saved preferred channel but reapplies it only after a new authenticated snapshot and receipt. The node does not need to persist the operating frequency. A gateway reboot while a node is on another channel is detected by the node's normal ACK timeout; the fast authenticated boot beacon remains future work. A dead radio or exhausted budget can delay recovery.

The firmware uses native `set_frequency()` then `configure()` on the 2026.11.3 driver; the simulator covers synchronous and asynchronous TX scheduling, not hardware retune timing. No native asynchronous TX qualification is implied. No profile migration outside the channel plan, multi-node operation, spectrum quality survey, bandwidth/SF/CR switching, per-subband airtime budget or automatic boot announcement is claimed.

## Counter fix

ESPHome 2026.11.3 DeltaFilter accepts `delta > min`, not `>=`. The three integer template sensors now use `delta: 0.5`, preserving change-only publication while allowing 0↔1 transitions. See `esphome/components/sensor/filter.cpp` in tag 2026.11.3. No new periodic log noise is intended. This must be confirmed on the real device.

## Qualification checklist

- Save 0.5.0 as a known baseline; update gateway then tracker. Confirm join, mDNS, counts and ping on bootstrap before selecting any new channel.
- Select 868.500 MHz and apply. Check both logs for `Testing operating channel 868500 kHz` and `Operating channel verified: 868500 kHz`; active profile should report 868500. Verify Ping, telemetry and local/remote power commands.
- Test 869.525 MHz if permitted for the installation. Verify the same behavior and confirm no automatic increase of TX power or duty budget.
- Reboot the node while gateway is operating away from bootstrap. Confirm discovery in a window, renewed session and restored preferred channel. Reboot gateway separately and wait for node ACK timeout and reassociation; verify automatic restoration of the saved preference.
- Use the return-to-bootstrap button; verify success and restart both. Confirm 868.300 remains active.
- For a loss test, interrupt the node's power just as migration is requested and re-enable it after timeout. Do not remove antennas while powered. Check recovery to bootstrap; automatic recovery can take more than one telemetry interval.
- Keep the remote gateway LAN OTA path available throughout. If a hardware regression occurs, pin both YAMLs to 0.5.0 and update gateway first, then node; previous firmware ignores the new preference namespace.

Run `python tests/run_host_tests.py`, `python tests/test_policy.py`, `python tests/check_distribution.py`, and `python tests/run_transport_sim.py`. The simulator uses real gateway/node C++ and AES-GCM/HMAC with fake radio, time and NVS. The simulated radio delivers packets only on the matching frequency. Actual ESPHome code generation, ESP-IDF build, HA Select behavior and RF reconfiguration are not validated by these host tests.

> RC2: multiple registered nodes block profile changes until RC3. For RENDEZVOUS, new peers enroll at bootstrap; see [RC2](multi-node-051-rc2.md).
