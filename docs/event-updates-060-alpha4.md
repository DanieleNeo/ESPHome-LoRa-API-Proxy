# 0.6.0-alpha4 — Change-triggered state snapshots and discovery diagnostics

## Scope and compatibility

Alpha4 builds on the field-tested alpha3 actuator implementation. It introduces bounded, state-change-triggered telemetry without adding a wire message, changing the catalog schema, changing the virtual ESPHome API or modifying PHY/airtime policy. The gateway still receives atomic snapshots, acknowledges them, and publishes changed values via the standard ESPHome integration. Upgrade both firmware versions to keep diagnostics consistent (gateway first). Preserve NVS, keys, existing YAML and the current operating PHY. No new frontend/card or mandatory YAML fields.

## State update policy

| Entity | Default trigger | Explicit opt-in |
| --- | --- | --- |
| Binary sensor | change or availability change | unnecessary |
| Authorized switch | change or availability change | unnecessary |
| Authorized number | change or availability change | unnecessary |
| Numeric sensor | periodic snapshot | `event_entities` object ID |
| Text sensor | periodic snapshot | `event_entities` object ID |
| Button | no state | not allowed |

Optional keys under `lora_api_node`:

```yaml
  event_updates: true
  event_min_interval: 10  # seconds; integer 5..3600
  event_entities:
    - battery_voltage
```

Defaults: enabled, 10 seconds, no extra entities. Set `event_updates: false` to retain periodic and explicitly requested snapshots only (omit `event_entities` in this case). IDs are stable **object IDs**, not arbitrary ESPHome C++ variable IDs. Invalid, non-exported or stateless IDs fail catalog setup with an explanatory error. Actuator authorization is still required separately.

The node samples eligible published ESPHome state at most every 250 ms when idle and eligible for an early transmission. It compares with the state captured by the previous acknowledged snapshot. State validity transitions are significant; two unavailable states are equivalent. Text compares validity and content. Numeric sensors compare rounded values at the declared `accuracy_decimals` (the actual snapshot retains unrounded values); binary, switch and number compare their published state. The GNSS validity guard applies equally to both the comparison and transmitted snapshot. GPS sensors are intentionally not event triggers by default.

This is latest-state synchronization, **not an event journal**. Short pulses, intermediate values and changes reversed before the next eligible observation can be coalesced or missed. It does not record every edge and is unsuitable for safety-critical or guaranteed event-counting applications; use a persistent counter for count-based telemetry. A locally changed state can trigger a snapshot even without any command from HA.

## Transport and scheduling

- An early snapshot uses the existing full/compact encoder, sequence, encryption, fragmentation, ACK/receipt and retry path; no new packet type or key. Full descriptor cadence and forced repair remain unchanged. A retry preserves the identical payload and nonce tuple.
- The interval is a minimum between start times for **early change-triggered** snapshots, not a radio latency guarantee or a minimum for explicit command/periodic snapshots. Normal interval, first association, command-triggered snapshot, retry and recovery take their existing paths. A successful early snapshot also refreshes the normal snapshot schedule.
- No early snapshot while a snapshot/receipt is outstanding or during local migration/trial/recovery. The existing per-packet durable airtime budget, telemetry reserve and gateway control rules still apply. If telemetry is denied, use the existing full-snapshot recovery at the normal schedule; do not loop attempting an early snapshot continuously.
- Gateway Monitor is exclusive and has no RF TX. Remote nodes are not synchronously informed of every Monitor session; they may transmit/retry under their own policy. There is no promised real-time bound while RF is busy, during discovery, with interference, or when airtime is exhausted.
- A remote actuator command continues to use its existing immediate receipt and requested follow-up snapshot; event throttling does not delay that path. Unchanged states do not cause unsolicited extra snapshots.

## Discovery diagnostics

Public, eligible but non-authorized actuator:

```
ENTITY_SKIPPED id=test_button reason=actuator_not_authorized
ACTUATOR_CATALOG exported=2 not_authorized=1
EVENT_CATALOG enabled=yes count=2 min_interval_ms=10000
```

Internal, disabled-by-default, explicitly excluded and unsupported subdevice entities are omitted before authorization checks. Unknown or non-public `export_actuators` IDs already failed closed in alpha3; keep that behavior. A selected change logs `EVENT_UPDATE id=...` at DEBUG before a snapshot attempt; that line alone does not establish delivery. Check gateway `Accepted snapshot` and node `Snapshot ACK`.

## Reference tracker validation

Keep the tested `export_actuators` allowlist. Add the following to the existing top-level `esphome` block, not a second `esphome` block:

```yaml
  on_boot:
    priority: -100
    then:
      - delay: 120s
      - switch.turn_on: test_switch
      - delay: 30s
      - switch.turn_off: test_switch
      - delay: 30s
      - number.set:
          id: test_number
          value: 75
```

This is a temporary test with virtual entities, not actual GPIOs. Use the template Switch/Number from alpha3 with those YAML IDs. The node must have finished association before testing; if it has not, postpone the local action or repeat. Keep normal telemetry at 180 seconds; observe local logs, `EVENT_UPDATE`, gateway `Accepted snapshot`, and HA state (without sending an HA command). Remove the temporary test sequence afterwards. Multiple local changes inside a 10-second early-update interval should converge to the latest state. An ordinary GPS value alone should not trigger an early update. Test with authorized or conducted/shielded RF operation under the existing policy.

## Qualification boundary and roadmap

Host C++ tests and simulated ESPHome component interfaces exercise the comparator, state changes, rate limit, compact snapshots, disabled policy and budget denial. Target ESPHome compilation and physical RF/HA integration must still be verified. No changes to the alpha3 PHY admission, maximum catalog of 16 entities or 640-byte descriptor limit. Additional entity types (Select, Light, Climate, Cover), catalog expansion, rich metadata and actual per-entity delta frames require a subsequent versioned design and separate qualification. OTA over LoRa remains a later milestone.
