# 0.5.2-alpha3 — Exclusive passive monitor

## Operating model

The shared gateway radio has mutually exclusive Operational and Monitor ownership. Start requests wait for pending radio transactions, queues, association candidates, IRQs and rendezvous activity to finish. The absolute safety deadline begins at the request. During ownership, normal LoRa receives are ignored and the gateway scheduler cannot send ACKs, commands, join offers or restart hints or open rendezvous windows. Commands received through the LAN API are rejected, not delayed. Network migrations, local power changes and member removal remain blocked. The native LAN API, Wi-Fi and OTA are not disabled by Monitor. No additional SPI client is created.

* `LoRa survey start` starts repeated passive sweeps until Stop or safety timeout. Ownership stays exclusive between sweeps. Repeated Start presses do not extend the deadline.
* `LoRa survey single sweep` runs one RSSI sweep and automatically restores Operational. This is not yet a protocol-aware Site Survey.
* `LoRa survey stop` cancels a running or pending request. All exit paths restore the previously committed PHY without changing the saved preference; verify RX before allowing TX. Failed restoration inhibits transport and retries every five seconds. A reboot defaults to Operational.

The planned Site Survey uses the same ownership contract, but performs a finite receive-only search across configured frequencies and modulation presets, then restores Operational automatically. Actual detection/classification is not in this release.

## Airtime and remote nodes

The gateway makes no LoRa transmissions and reserves no airtime while Monitor owns the radio; normal aging and durable checkpoint maintenance continue. No budget or policy override is required. This is not a network-wide quiet period: unmodified remote nodes continue their normal scheduled transmissions, retries and discovery, subject to their own budgets. They can exhaust their budget or lose their session. Virtual-node states are last received values and expire normally; after Monitor they recover via the existing normal discovery/telemetry logic. Do not assume instant recovery. A coordinated authenticated quiet lease, including its pre-monitor control traffic and failure/recovery behavior, remains a future protocol change. Short monitor sessions are advisable until that is implemented.

## Installation

Apply the alpha2-to-alpha3 patch, rebuild the gateway, keep NVS and actual credentials. Tracker already on alpha1-fix1 or later does not require an update. Existing `lora_gateway_survey` YAML remains valid; all entity IDs and six chunk wire-format fields remain unchanged. Optional settings:

```yaml
lora_gateway_survey:
  # Retain all other existing fields.
  sweep_pause_ms: 250
  monitor_timeout_seconds: 300
```

The timeout range is 30–1800 seconds, default 300. The interval remains configurable (100–60000 ms, old default 1500 ms). The default 141-bin sweep has about 13–14 s of sampling and settling, plus actual driver/loop latency; measure on hardware. Replacing the frontend JS and changing the dashboard resource query to `?v=3` exposes Start monitor and an adaptive RSSI axis. Card YAML and entity IDs are unchanged. The standalone survey retains its existing Start/Stop semantics.

## Qualification

Alpha2 was reported working by the user. Alpha3 host regression exercises continuous ownership across complete sweeps, no gateway TX/airtime during monitor, rejected command, interrupted remote snapshot, restoration of non-bootstrap PHY and subsequent confirmed Ping, timeout while waiting and while active, no partial sweep publication, GPIO BUSY failure and fail-closed restore. Shared scanning remains limited to the legacy synchronous driver; physical RF, complete ESPHome build, UI and long network recovery require target qualification.
