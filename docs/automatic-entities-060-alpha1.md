# 0.6.0-alpha1 — Automatic numeric entity discovery

## Scope and compatibility

This is the first milestone of automatic entity discovery. It does not introduce a new radio protocol. The alpha2 gateway, virtual native API, Spectrum Analyzer, Site Survey, frontend, authenticated sessions, durable airtime budget, and NVS format are unchanged. Only the node needs to be rebuilt. Use ESPHome 2026.11.3 / ESP-IDF for the first target qualification.

When `lora_api_node.sensors` is omitted, the node enumerates the ESPHome sensor registry (`App.get_sensors()`) at late setup, before allocating a radio epoch or transmitting. Every eligible native numeric sensor is exported with its ESPHome object ID, name, unit, device class and decimal precision (clamped to the existing wire range 0–7). The snapshot reads the filtered state; sensors that have not yet published a state are advertised with missing values. The catalog is sorted by object ID once at boot; compact frames retain the same order and descriptor fingerprint. An existing explicit `sensors` list selects legacy manual mode and retains the supplied metadata, IDs and order. The legacy identity defaults remain unchanged in manual mode. In automatic mode an omitted `node_name` or `friendly_name` is taken from the application (friendly name falls back to hostname).

The existing virtual API derives entity keys from the wire object ID. Keeping the same IDs and MAC preserves that identity across the migration, even if descriptor order changes. Changing a native sensor name may change its object ID and therefore its identity. Use manual mapping for custom legacy IDs if necessary. No entity is deleted from the HA entity registry by this firmware; HA handles its own registry and rediscovery.

## Tracker migration

First update the external component repository to the new revision. Preserve radio policy, allowed channels, discovery mode, network ID, physical hardware, secrets, node name, MAC and NVS. In the existing tracker YAML delete the `sensors:` list under `lora_api_node` only, NOT the native `sensor:` or `gps:` configuration. Add `nmea_fix_guard: true`. Keep the original NMEA callback. For the reference tracker, set the original presentation metadata in native declarations: altitude/speed/course precision 1, HDOP precision 2, battery voltage class `voltage`, unit `V`, precision 2. Latitude/longitude precision 6 and satellite precision 0 are native GPS defaults. The updated tracker.yaml, tracker.local.yaml and packages/tracker.yaml examples include these settings. They are reference configurations, not a replacement for installation-specific RF policy or secrets.

Example generic node (merge with the actual radio and sensor hardware configuration):

```yaml
lora_api_node:
  id: radio_node
  radio_id: sx1262_hw
  radio_key: !secret lora_radio_key
  radio_discovery: true
  network_id: home
  # Optional. Omit to use esphome.name / friendly_name.
  # node_name: remote-node
  # friendly_name: Remote node
```

To exclude a specific otherwise public sensor, optionally use `exclude_sensors: [local_sensor_id]` under `lora_api_node`. This option is only accepted in automatic mode; use `internal: true` in a native declaration if the sensor is never meant for any frontend. Automatic discovery also excludes `disabled_by_default` sensors, and skips ESPHome sub-device entities (with a warning) because the current wire format has no sub-device metadata. An explicit manual map can select sensors intentionally, including internal ones, as before. No writable entity is automatically exposed.

## GNSS guard

The existing NMEA/RMC validity check is opt-in for automatic mode (`nmea_fix_guard: true`), default-on for legacy manual mode. It suppresses `latitude`, `longitude`, `altitude`, `speed` and `course` without a fresh valid RMC fix; `satellites` and `hdop` require a fresh RMC sentence. This is the reference tracker convention, not a general GPS detector. A generic numeric sensor called Speed must not be masked just because the node has no GPS.

## Limits and failure handling

The existing transport is intentionally unchanged: 1–16 numeric sensors and at most 640 bytes in a complete modern snapshot including its marker (4 fragments × 160 bytes). Individual byte limits are 31 for object ID, 63 for name, 16 for unit and 24 for device class. Hostname and friendly name limits remain 31 and 63 bytes. IDs must satisfy the current wire character rules; `proxy_` is reserved for gateway controls/diagnostics. Duplicate IDs, reserved key collisions, invalid descriptors, empty catalogs and descriptor overflow are diagnosed before TX; the node component fails rather than silently publishing a truncated catalog. Shorten labels, exclude unnecessary sensors or use explicit manual mapping to correct the configuration. The descriptor and compact snapshot are the same format as alpha2; no extra per-snapshot metadata cost is introduced.

No new support for binary sensors, text sensors, switches, numbers, buttons, lights, state_class, icon, entity category or sub-devices is implied. Those require typed descriptors and, for controls, authenticated confirmed remote actions. They are planned for later 0.6.x milestones. Catalog discovery runs at startup, not continuously; changing YAML requires rebuilding the node as usual. Sensor values are still transmitted at the configured snapshot interval, not at every native sensor update.

## Qualification

Host regression uses simulated ESPHome registry, NVS and radio plus real AES-GCM/HMAC, exercising the unchanged gateway with the new automatic node. Includes exclusions, stable ordering, native metadata, missing state, compact updates, GNSS opt-in, invalid catalogs, and legacy transport regression on both driver mocks. This is not a target build or a live HA test. The actual metadata/registry interfaces were checked against ESPHome 2026.11.3 source:

- https://github.com/esphome/esphome/blob/2026.11.3/esphome/core/application.h
- https://github.com/esphome/esphome/blob/2026.11.3/esphome/core/entity_base.h
- https://github.com/esphome/esphome/blob/2026.11.3/esphome/core/entity_base.cpp
- https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/gps/__init__.py

On the reference tracker, verify `ENTITY_CATALOG mode=automatic count=8` and the eight `ENTITY_EXPORT` entries at boot. Then verify the gateway accepts a full descriptor and subsequent compact updates, the existing virtual device remains linked, coordinates become available only with a valid fix, and the original radio controls still work. Add one public numeric sensor and one internal sensor in a test configuration: only the public one should appear after flashing, without any `lora_api_node.sensors` mapping or gateway change. Keep the known-good manual configuration for rollback. Do not erase NVS.
