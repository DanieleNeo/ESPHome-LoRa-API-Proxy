# 0.6.0-alpha5 — Extended entity capacity and metadata

## Scope

Baseline: 0.6.0-alpha4 (change-triggered state snapshots, user-confirmed hardware operation). This release expands the existing descriptor rather than introducing a delta transport or additional writable entity kinds.

| Limit | Legacy / alpha4 | Extended / alpha5 |
| --- | ---: | ---: |
| Exported entities per node (excluding gateway diagnostics) | 16 | 32 |
| Serialized full descriptor, including values | 640 B | 1280 B |
| Data fragments | 4 | 8 |
| Maximum encrypted radio packet | 194 B | 194 B |
| Maximum fragment plaintext | 160 B | 160 B |
| Numeric, binary, text, switch, button, number | Yes | Yes |
| Native icon, category, numeric state class | No | Yes |

Both the byte and count limits must be satisfied. Actual capacity depends on IDs, names, icons, units, types, and text values. The node validates worst-case text size (64 UTF-8 bytes per Text Sensor) before reserving an epoch/transmitting. It rejects the entire invalid catalog; it never silently truncates entities. Per-field limits on ID (31), name (63), unit (16), device class (24), and text (64) are unchanged; icon allows up to 63 UTF-8 bytes. Existing exclusions and authorization still apply, including internal/disabled-by-default/subdevice filtering. Button remains stateless.

## Upgrade and YAML

1. Apply the incremental patch over alpha4 or extract the full repository. No deleted files.
2. Push the updated external components to Git. Update gateway first, then tracker(s). Keep the current operating PHY, keys, Wi-Fi credentials, and NVS. A new gateway accepts old numeric/typed descriptors as well as extended ones; an old gateway cannot decode the extended marker. This is a one-way reader compatibility guarantee, not automatic version negotiation.
3. No mandatory YAML changes. The node's new option defaults true:

```yaml
lora_api_node:
  # Keep all existing settings and actuator allowlist.
  extended_catalog: true
```

`extended_catalog: false` selects the former 16-entity/640-byte wire format. Use this explicitly if a node must remain compatible with an alpha4 gateway. The option also applies to manual numeric mappings. `export_actuators` and all event-update settings remain unchanged. No frontend/card update required.

## Metadata and Home Assistant

The node reads `icon`, `entity_category` and numeric `state_class` from the native ESPHome entity registry, including explicit manual sensor mappings; the manually supplied name, unit, class and decimal precision remain authoritative in manual mode. State class is no longer unconditionally advertised as measurement in extended mode. Native classes none, measurement, total_increasing, total and measurement_angle are preserved. Entity categories none, config and diagnostic are preserved. No new force-update or number mode semantics are introduced. Home Assistant may update discovery metadata on reconnect; existing user-customized entity names/icons need not be overwritten. Existing object IDs and FNV keys remain stable. Note that changing a previously incorrect state class can affect long-term statistics interpretation; check HA statistics for any old stored metadata that needs repair.

The extended descriptor starts with `00 FE`; old typed descriptors retain `00 FF` and numeric descriptors retain their historical encoding. Each extended typed field adds length-prefixed icon (0–63 bytes), uint8 category (0–2) and uint8 state class (0–4; zero for non-numeric fields) immediately after the existing kind-specific traits and before the existing typed value. All-numeric catalogs may also use the extended marker. Existing compact states (`00 00`, 32-bit schema fingerprint, count, typed values) are unchanged structurally; the extended fingerprint includes metadata, so a stale descriptor or actuator command is rejected. Legacy numeric and typed fingerprints are byte-identical for the old format. The header, GCM nonce, epoch and authentication key schedule are unchanged. Control/discovery remain single-fragment; data admits up to eight fragments.

## Timing and airtime

The maximum physical frame length and 3.5 s PHY admission bound remain unchanged. At eight full fragments the conservative total data airtime is at most 28 s; seven 2 s inter-fragment gaps can bring the attempt to roughly 42 s, excluding scheduling, ACK, receipt and retries. The first-to-last arrival can exceed the old 30 s limit. For >4 fragments, use a 60 s assembly lifetime and 10 s idle limit; the gateway holds off competing radio work for up to 20 s after the last unique fragment, including the ACK timeout and retry startup; an extended retry starting at fragment zero after a quiet gap can restart incomplete reassembly, duplicate-final response recovery is extended to 60 s, and the node's initial operating-PHY trial for a catalog potentially exceeding four fragments can last up to 120 s. A catalog of four fragments or fewer retains the earlier 30 s trial. The actual elapsed time depends on PHY and RF quality; no real-time delivery guarantee.

A large attempt preflights the complete estimated frame airtime against the current applicable ceiling; every frame still requires the existing durable reservation. A failed storage reservation or a change in budget can still interrupt an attempt. No budget increase, bypass, debt reset or policy modification. Periodic full descriptor cadence, compact telemetry, event coalescing, encryption, retry, ACK and actuator receipt behavior remain. The extra metadata is transmitted in full descriptors only; compact state updates do not repeat it. Passive Site Survey header evidence understands eight-fragment data without treating it as authenticated network identification.

## Validation on the reference tracker

The file `extended-catalog-test.example.yaml` contains six virtual numeric sensors to append to the existing `sensor:` list. With the previous 8 numeric sensors and 3 exported test actuators, this should produce 17 exported entities. Verify `ENTITY_CATALOG ... count=17 format=extended`, `CATALOG_CAPACITY bytes=... limit=1280 fragments=...`, successful association, ACK, and the new sensors in Home Assistant. The actual byte count depends on your native metadata. Verify the energy sensor has `total_increasing`, `kWh`, the declared icon and diagnostic category. Confirm Switch/Number/Button and event updates still work. Remove the test sensors after qualification and reflash. Do not remove the virtual device from HA merely to refresh its discovery; reload its integration if needed. No GPIO or radio-policy changes are necessary.

## Qualification boundary

The host codec tests and both simulated transport paths are recorded in `tests/host-results.txt`. The simulation models C++ gateway/node logic, packet airtime, AES-GCM/HMAC and persistence through stubs. It does not test real ESPHome code generation, ESP-IDF, ESP32 memory/driver, physical RF, LAN Noise handshake or real HA discovery. The 8-node / 32-entity simultaneous memory and traffic load is not hardware-qualified. The next step is authenticated per-entity delta state transport with periodic full repair; Select and other additional actuators remain subsequent work.
