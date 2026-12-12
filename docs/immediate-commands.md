# 0.4.1 — Immediate downlink and local RF policies

> For subsequent transport hardening and upgrade instructions, see [0.4.2](transport-042.md).

## Upgrade from 0.4.0

The 0.4.0 gateway and node were exercised on ESPHome 2026.11.3 / ESP-IDF 5.5.6. This release adds independent authenticated downlinks while preserving the original API keys, entity IDs, GPIO, credentials, bootstrap modulation and NVS settings. It is a host-tested hardware candidate, not an ESP32 qualification.

1. Tag the working 0.4.0 commit and apply the incremental archive at the repository root. No files need to be deleted. Commit and push.
2. Copy the new standalone YAMLs, keeping the real Wi-Fi, OTA, API and radio secrets and any fallback AP/static IP configuration. Do not erase NVS.
3. Upgrade the gateway by its normal Wi-Fi OTA **first**. The gateway still accepts a 0.4.0 node (legacy snapshot-piggyback commands, 10 dBm cap), and 0.3.x telemetry (read-only).
4. Upgrade the node by USB. A 0.4.0 gateway cannot decode the extended 0.4.1 receipt; do not use that combination.
5. The first authenticated snapshot ACK receipt advertises the node's capabilities. The proxy reconnects its virtual clients when these capabilities change; reload the existing ESPHome integration if its entity list or Number range is not refreshed. No new HA integration or device registration is required.

## Commands and scheduling

For an always-listening 0.4.1 node, Number and Button requests enter a FIFO of four pending jobs plus one in flight. They do not wait for the next snapshot. Snapshot ACKs and incomplete fragmented uplinks take priority; a half-duplex radio cannot receive while transmitting. A job that cannot start within 30 seconds expires. The gateway attempts a standalone command at most three times with increasing retry delay (1.85 s, 2.2 s, 2.55 s after each synchronous TX). Airtime exhaustion results in an explicit failure, not automatic budget bypass. The same sealed packet is retransmitted on every retry. The node caches a receipt per stream and does not repeat the operation on duplicate delivery.

The ACK of periodic telemetry remains independent. Standalone commands are addressed to the current node MAC/boot epoch. The first fresh snapshot ACK binds the current gateway MAC/epoch. Later ACKs and standalone commands use separate high-water marks inside that authenticated gateway epoch; an older gateway epoch is rejected once a new one has been established. A node reboot changes its durable boot epoch, rejecting commands addressed to its old session. The gateway only accepts receipts matching a currently outstanding frame and node epoch; older cached receipts cannot overwrite newer applied settings. The gateway registry/replay ledger remains in RAM: this is not complete persistent replay protection or mutual enrollment. Peers sharing the root key are trusted. Never erase epoch NVS and reuse the same keys.

The node's normal power and interval values are saved in one NVS setting. The gateway publishes confirmed settings only after an authenticated receipt. `Unconfirmed` means the outcome is uncertain; a later snapshot ACK receipt reconciles the actual settings. Do not treat it as proof of non-execution. The `Ping` operation changes no state and returns a receipt. A snapshot button schedules an extra update about one second after executing the command (subject to RX/TX, pending ACK and airtime availability). The normal period remains unchanged.

### New entities on the virtual device

- `LoRa ping`: button.
- `LoRa command latency`: milliseconds from enqueue to confirmed receipt, including scheduling/retries. It is not a pure RF airtime measurement. It expires after the diagnostic timeout.
- `LoRa command status`: includes elapsed milliseconds and attempt count on a confirmed or rejected command.
- Existing `LoRa TX power` Number: upper bound is the node's authenticated effective cap, not a hard-coded 10 dBm. The node also reports its configured hardware ceiling and policy ID in the gateway log. The ceiling is declared by the installer, not discovered by measuring the radio.

With the original eight tracker sensors, the new node exposes 18 entities (12 existing numeric sensors, two Number controls, two Buttons, one text status and one latency sensor). Existing IDs remain stable. The normal ESPHome LAN API ping is separate from the LoRa ping button.

## RF policy

The currently qualified **shared modulation is still fixed** at 868.3 MHz, SF7, BW125, CR4/5, preamble 8, CRC on, explicit header and sync 0x1424. The policy does not retune the network; coordinated migration is planned. Initial TX power can be specified locally if the native `sx126x.pa_power` matches it.

Three profiles are available:

| Profile | Constraints |
| --- | --- |
| `EU868` | At this bootstrap channel, nominal 14 dBm ERP and up to 1% duty cycle (conservative duty-cycle option); configured hardware and antenna net gain must also be considered. |
| `LICENSED` | Installer specifies the actual permitted conducted TX cap and duty cycle, bounded by configured hardware. This profile does not confer any authorization. |
| `LABORATORY` | Installer specifies limits for conducted/shielded tests where external emissions are prevented; bounded by hardware. |

See the [consolidated EU SRD decision](https://eur-lex.europa.eu/legal-content/EN/TXT/?uri=CELEX%3A02006D0771%2801%29-20250123), band 48, and [Semtech SX1262 product information](https://www.semtech.com/products/wireless-rf/lora-connect/sx1262). Verify applicable national rules, the board rating, antenna net gain (dBd, including losses), actual radiated power, other traffic and emission limits. These software checks are not a certification or compliance guarantee. An amateur license does not by itself grant unrestricted access to 868 MHz.

The supplied configuration deliberately preserves the previous 10 dBm cap because actual antenna gain and board limits have not been measured. There is no longer an immutable 10 dBm limit. Set each device's policy independently. For a verified net antenna gain of 0 dBd and equipment rated for at least 14 dBm, an example EU868 policy is:

```yaml
radio_policy:
  profile: EU868
  hardware_max_tx_power: 22
  initial_tx_power: 10
  antenna_net_gain_dbd: 0
  max_tx_power: 14
  duty_cycle_percent: 1
```

A positive 2 dBd net gain would instead require a cap of at most 12 dBm with this policy. For conservative setup allow margin for actual output/antenna tolerances. The initial setting must also be within the cap. `hardware_max_tx_power` describes the board limit, capped by the declared driver (SX1261: 15 dBm, SX1262: 22 dBm); set a lower value if the board requires it. To change only the cap, leave `sx126x.pa_power` and `initial_tx_power` unchanged. The gateway YAML uses a shared YAML anchor so `lora_radio` and `lora_api_gateway` apply the same policy.

For **authorized or shielded testing only**, the following illustrates an explicitly configured ceiling; replace the power/duty values with the actual authorized limits:

```yaml
radio_policy:
  profile: LICENSED
  hardware_max_tx_power: 22
  initial_tx_power: 10
  max_tx_power: 22
  duty_cycle_percent: 100
  antenna_net_gain_dbd: 0
```

`100` disables the software duty-cycle cap for this explicitly selected non-EU policy; it does not change frequency, create legal permission, bypass hardware validation, remove half-duplex scheduling or eliminate physical limits. Choose a lower value when required. Never enable this for ordinary SRD operation. For EU868 the duty budget cannot exceed 1%. All attempted transmissions, including retries, are charged to the same rolling-hour ledger, aggregated conservatively in one-minute buckets. The ledger remains RAM-only; do not restart repeatedly to circumvent duty-cycle accounting. Changing policy requires rebuilding the affected firmware in this release.

## Hardware qualification checklist

- Verify OTA, Wi-Fi, native gateway API and mDNS after gateway upgrade, before touching the tracker.
- Verify the original 0.4.0 tracker is still accepted; update the tracker and check the `Node capabilities` message and the new entity list.
- With the regular telemetry interval 180 s, press `LoRa ping` halfway through the interval. Check `Immediate downlink`, tracker `Immediate ... command`, and confirmation/latency on the gateway. Target is under one second when idle at SF7; not a hard guarantee.
- Change power 10 to 8 dBm and back, without waiting for the next periodic snapshot. Check the actual confirmed value and persistence after a USB restart. Increase above 10 only after verifying the installation policy.
- Change the interval to 120 and back to 180; request a snapshot; verify independent scheduling and data. Send several jobs consecutively, inspect rejection/confirmation rather than assuming success.
- Reboot the gateway and verify full descriptor recovery, new session capability handshake and ping. Check the logs from both endpoints at overlapping times.
- Where practical, test a brief radio outage without changing regional settings: bounded retries and uncertain outcome reporting. Restore connectivity and check reconciliation.

## Tests and limitations

`python tests/run_host_tests.py`, `python tests/test_policy.py`, `python tests/check_distribution.py`. Optional Linux host test: `python tests/run_transport_sim.py` (g++ and OpenSSL development headers). The latter executes the actual gateway/node C++ with fake hardware, deterministic packet loss, simulated NVS and real host AES-GCM/HMAC. It covers standalone power/interval, lost receipt, exactly-once setting under duplicate delivery, bounded queue, local policy rejection, uncertain outcome and reconciliation, ping, snapshot, restart recovery, stale command rejection and exhausted airtime. It does not model actual RF collision/capture, ESPHome codegen, ESP-IDF, Noise sockets, native mDNS or physical NVS/driver behavior. The native driver still transmits synchronously; async TX, persistent replay protection and a persistent duty ledger are open. Low-power receive windows, automatic association, frequency migration, multi-node and OTA remain future phases.
