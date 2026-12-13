# 0.6.0-alpha6 — Delta state transport

Baseline: 0.6.0-alpha5. The gateway must be upgraded before nodes. The ESPHome virtual API, entity identifiers, RF PHY, maximum packet size, authenticated association, AES-GCM keys and nonce, persistent replay watermark and airtime ledger are unchanged. No mandatory YAML changes.

## State synchronization

The initial association and recovery always send a full descriptor. Periodic telemetry sends all current values (or a full descriptor at the existing sequence cadence, every tenth sequence), independently of successful early updates. Explicit snapshot requests and actuator follow-ups continue to send all values. Event eligibility, numeric display-precision thresholds, coalescing and the configured minimum interval remain the alpha4 mechanism. On an eligible early snapshot, all sampled fields are compared against the exact previous acknowledged state, including incidental changes in ordinary sensors. Numeric values are compared exactly for transport, rather than rounding and silently claiming an unchanged value. A Button has no state. If there are no changes, no suitable baseline, or the delta is not strictly smaller than the all-values packet, the existing encoding is used. A periodic full-state packet is not the same as a full descriptor: the latter also includes metadata.

### Wire encoding

Authenticated data plaintext prefix `00 FD` distinguishes delta from the old numeric, compact `00 00`, typed `00 FF` and extended `00 FE` formats. It is not a new radio header version. Fields are little endian:

| Offset | Size | Description |
|---|---:|---|
| 0 | 2 | `00 FD` |
| 2 | 4 | Existing catalog schema fingerprint |
| 6 | 4 | Sequence of the acknowledged baseline |
| 10 | 4 | Nonzero changed-field bitmap, bit 0 to 31 |
| 14 | variable | Existing typed value encoding, in ascending catalog order |

Only authenticated associated nodes with an extended catalog can send deltas. A new gateway accepts old compact and descriptor frames. The gateway requires a matching MAC, boot epoch, session, schema, and exact last accepted sequence; rejects out-of-range/empty bitmaps, Button state, malformed and trailing bytes, and never commits invalid data to the watermark. The receiver reconstructs a full current state before application, refreshes the availability of unchanged fields, and retains it as the next baseline. No separate cache of entity indices is persisted. The node only uses the last frozen state as its baseline after a valid snapshot ACK. Retries reuse identical ciphertext inputs; no new content under a reused nonce. When retries fail, existing reassociation/full-descriptor recovery applies. A loss of the gateway RAM state never silently applies an orphan delta. The existing per-fragment reservations and control reserve are preserved.

## Configuration

`delta_updates: true` is the default in `lora_api_node`. Set it to `false` for a node that needs to communicate with an alpha5 gateway (extended format remains compatible); `extended_catalog: false` also disables deltas and selects the older catalog capacity. A new gateway accepts alpha4/alpha5 nodes. No change to keys, NVS or card. Keep the existing operating PHY during upgrade.

For GPS, optionally configure `event_entities: [latitude, longitude]` and a suitable `event_min_interval` (seconds). This is still latest-state synchronization, not a position event journal. GNSS noise can produce frequent updates even at rest; do not lower intervals blindly. The project keeps the existing duty budget, which may delay transmission. LABORATORY settings require authorized or shielded/ conducted RF conditions.

## Example payload sizes

For 32 numeric states, compact all-values plaintext is 7 + 32*4 = 135 bytes; a one-numeric delta is 14 + 4 = 18 bytes. Including the 34-byte RF framing/authentication overhead gives 169 versus 52 bytes; ACK/receipt, coding, retries and PHY airtime are additional. Actual savings depend on catalog, changes and PHY. No battery-life or real RF measurements are implied.

## Field qualification

Update gateway first, then tracker. Look for `DELTA_TX seq=... base=... mask=... bytes=... full=...` and `DELTA_RX seq=... bytes=...` in DEBUG logs. Use the existing local on_boot switch/number test; leave enough time for association. Stable numeric test sensors help isolate a sparse update. Verify unchanged values stay available, changed values update, periodic all-values refresh still arrives, explicit snapshot still works, and gateway restart recovers by descriptor. A very small or busy catalog may select the old encoding intentionally. See `tests/host-results.txt` for executed host checks. ESP32 target compilation and physical qualification are separate.
