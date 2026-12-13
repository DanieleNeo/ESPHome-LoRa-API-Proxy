# 0.5.3-alpha1 — Passive Site Survey, first hardware candidate

Baseline: 0.5.2-alpha4 plus alpha4-ui1. Gateway only; no node wire, driver,
Wi-Fi/API/OTA settings, NVS schema or regulatory policy change. Keep the existing
ESPHome 2026.11.3 native synchronous SX126x backend. The async native backend
still intentionally rejects shared survey use. No new external component is needed.

## Spectrum field evidence

The 13 December 2026 `loragw866-logs (16).txt` field log confirms the shared
alpha4 GFSK engine on ESP32-S3. Median reported acquisition times: 549 ms for the
initial 58.6 kHz session (54 reports); 157 ms for the next 58.6 kHz session
(excluding its initial zero reading); 168 ms for another 58.6 kHz session;
258–259 ms for the 234.3 kHz sessions. The logs do not explicitly identify every
selected acquisition preset. In the last session, the last periodic counter
was 112 acquired / 60 published at 17:51:21.899. Stop at 17:51:22.307, accepted
snapshot at 17:51:32.849 and confirmed ACK at 17:51:33.590. These are sample
statistics, not a long-duration qualification or calibrated RF measurements.
Wide RX bandwidth with a smaller step creates strongly overlapping measurement
bins. Earlier reassociation retries remain a separate field investigation.
No observed survey error; one native gateway component long-operation warning
(133 ms) immediately after the first Stop. The initial flash-chip hint is not
related to the survey. This release also publishes the final performance counters
on Stop, timeout and single-sweep completion, instead of leaving the last 1 Hz
report or Waiting for radio visible.

## Scope

Site Survey is a bounded passive **PHY candidate search**, not a network scanner
that identifies or joins meshes. The spectrum monitor remains continuous and
unchanged except for its final counter update. Both, and RF-BENCH1, are mutually
exclusive. Site Survey takes the same exclusive gateway radio lease, checks
BUSY/DIO1, masks DIO routing, and keeps ownership until restore. No gateway
LoRa TX, ACK, discovery or airtime reservation is allowed while owned. Remote
nodes may still attempt transmissions (coordinated silence remains future work).
Wi-Fi/API/OTA stay available; a delayed restore retains the lease and inhibits
transport until native LoRa restoration succeeds.

## Candidate catalog and timing

| Profile candidate | Frequency | BW | SF | CR | Sync register |
|---|---:|---:|---:|---:|---:|
| Proxy PHY | active PHY | active | active | active | read before retuning |
| Meshtastic Long Fast | 869.525 MHz | 250 kHz | 11 | 4/5 | 0x24B4 |
| Meshtastic Medium Slow | 869.525 MHz | 250 kHz | 10 | 4/5 | 0x24B4 |
| Meshtastic Medium Fast | 869.525 MHz | 250 kHz | 9 | 4/5 | 0x24B4 |
| MeshCore Narrow | 869.618 MHz | 62.5 kHz | 8 | 4/8 | 0x1424 |

These are selected European candidate profiles, not exhaustive regional defaults.
MeshCore builds/settings can differ (including CR4/5); explicit-header LoRa CR
and CRC are described by the received header. No assertion about a particular
network is made from the configured CR or sync word. The active proxy PHY is
captured after lease acquisition; it is not changed or persisted by the survey.

Two sequential visits per profile, 15 s per visit by default = 150 s nominal,
plus configuration/restore overhead. `site_dwell_seconds: 5..60` under the
existing `lora_gateway_survey:` block optionally changes the dwell at compile
time. Hard watchdog = 10 * dwell + 30 s from start (including lease wait).
Results are retained in RAM until next search or reboot, with partial results
on Stop/error/timeout. Unvisited profiles have zero observed time or Not measured.
No automatic frequency migration or recommendation is made.

For each candidate the driver configures continuous explicit-header LoRa RX,
standard IQ, selected sync word and LDRO when needed. It polls IRQ status every
20 ms on the ordinary ESPHome loop, counts latched preamble/header/RX_DONE/error
flags, clears observed flags, and reads only packet RSSI from GetPacketStatus
for RX_DONE without header/CRC error flags. The only allowed new register write
is the two-byte LoRa sync register (0x0740/0x0741); no buffer reads, address
collection, payload decryption, TX or transmit-capable CAD mode. Native cached
PHY and board settings are reset/reapplied by the existing restoration path;
RX mode and LoRa packet type checked before releasing ownership. If recovery
fails, retry every five seconds as before.

An RX event is not a verified protocol packet, nor proof that CRC was present,
nor a count of unique devices. Preamble flags are weaker evidence than header
or RX events and can be false positives. A 20 ms polling schedule may coalesce
multiple latched events and some frames may be missed during retune/dwell
rotation. No result is not proof of no network. Do not compare raw counts as
network populations or airtime occupancy. Site Survey cannot identify encrypted
network names or membership; public header recognition (with explicit validation)
is a later stage. It also does not yet include all possible PHYs/custom profiles.
The 869.525 MHz link issue remains unproven.

## Home Assistant

The component automatically generates `LoRa site survey start` (button),
`LoRa site survey summary` and five `LoRa site survey profile N` text sensors.
Existing `LoRa survey stop` cancels the active monitor or survey. Progress also
appears in `LoRa survey status` as `Monitor - site survey ...`; the spectrum card
keeps the previous complete frame while the radio is listening for packets.
No gateway YAML changes are mandatory. The frontend source is still
`frontend/lora-survey-card.js` in the repository. The distributed browser file
is named `lora-spectrum-card.js` (same content). Replace `/config/www/lora-spectrum-card.js`,
resource `/local/lora-spectrum-card.js?v=053a1`, Ctrl+F5, use the existing
`custom:lora-spectrum-card` with the added `site` mapping in
`frontend/gateway-survey-card.yaml`. Verify actual entity IDs in HA. The optional
collapsible Site Survey panel shows the five results; its Start is disabled
while another radio task is active. The existing card remains usable without
the optional `site` configuration. The header displays `0.5.3 · A1`.

## Qualification

Host simulation tests the real C++ scheduler, five candidate PHYs, two visits,
observed dwell, IRQ evidence, CRC error distinction, zero transport TX/NVS
changes, fixed sync-register allowlist, no payload reads, restore, Stop,
invalid status and acquisition timeout. Legacy and async regression suites,
standalone survey, codec, policy, parser and browser regressions pass. Browser
simulation exercises the new site section, shared Stop and start interlock.
No target ESPHome build or live RF protocol reception is claimed for this alpha.
Test first with existing devices: verify baseline Ping, start Site Survey,
wait for automatic restore, confirm Ping/telemetry, send full log including
SITE_SURVEY_VISIT and SITE_SURVEY_END and the profile text-sensor results.
The gateway may not hear its own tracker during a short visit. Increase dwell
or run again if appropriate; do not generate test transmissions beyond permitted
policy limits. Never erase NVS. A field test with known Meshtastic/MeshCore
sources is needed before protocol classification can be considered qualified.

## References (accessed 2026-12-13)

- Semtech SX126x driver: https://github.com/Lora-net/sx126x_driver/blob/master/src/sx126x.c
- Meshtastic radio settings: https://meshtastic.org/docs/overview/radio-settings/
- Meshtastic SX1262 sync mapping: https://github.com/Lora-net/radio_firmware_images/issues/7
- MeshCore build defaults: https://github.com/meshcore-dev/MeshCore/blob/main/platformio.ini
- MeshCore Europe narrow example: https://github.com/meshcore-europe/meshcore-info.eu/blob/main/content/en/repeater-guide.md

## UI1 first-press fix

Field log `loragw866-logs (17).txt` confirms the alpha1 firmware boots, runs the spectrum monitor, then returns to operational RX/TX with confirmed tracker snapshots. No Site Survey visit/end is present. The screenshot shows Start disabled and Not run. The card incorrectly rejected `unknown` button state, which HA uses before first press (https://contributors.home-assistant.io/core/entities/button/). UI1 separates button availability from state-value validation; missing/unavailable buttons and existing busy/draft interlocks remain blocked. The site panel explains the reason. Replace browser JS, use `?v=053a1ui1`, retain YAML and firmware. Live Site Survey RF qualification is still pending.


## UI2 Site Survey presentation

Field log `loragw866-logs (18).txt` shows all ten visits from 18:42:52.820 through 18:45:08.078; the capture ends during the final visit, so final restore is not established by this file. The accompanying screenshot shows RX evidence for Proxy PHY, Meshtastic Medium Fast and MeshCore Narrow, not confirmed network identities.

UI2 is frontend-only, based on alpha1-ui1. It parses the existing report strings and displays a compact table (MHz, SF, bandwidth, CR, peak RSSI, RX count, observed seconds, preamble, header and errors). RSSI bars are an absolute display scale: 1 below -110 dBm, 2 from -110 dBm, 3 from -90 dBm, 4 from -70 dBm. No RSSI means no bars; these are not SNR or link-quality measures. Counts reflect the reports received after completed visits, not live packet-by-packet data. Unknown/malformed reports are not counted as zero measurements.

The ten-segment progress indicator uses the actual pass and profile in the gateway status. A rotating radar and pulsing current segment indicate RX monitoring, not packet detections. No fabricated countdown or timing assumption is used; custom dwell settings remain compatible. Scan order is locked during listening. Sorting is available when inactive. Stop invokes the existing shared stop entity. The firmware remains the source of truth for completion and restoration. Partial progress may be unavailable after a browser reload if the scan has already ended. The frontend cannot guarantee coherence of separate HA entity updates across a scan boundary because the existing report format has no session ID.

Installation: replace `lora-spectrum-card.js` in `/config/www`, update the resource to `/local/lora-spectrum-card.js?v=053a1ui2`, refresh the browser. The existing card YAML and firmware remain unchanged. Version label: `0.5.3 · A1 UI2`. Regression: Node decoders and Chromium state-feed tests at 340, 620 and 930 px; no live Home Assistant test.
