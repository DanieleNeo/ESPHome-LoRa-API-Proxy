# 0.6.0-alpha7 — Native Select and movement-aware telemetry

## Scope and compatibility

This release starts from alpha6. The gateway must be upgraded before nodes that export Select. Other entity kinds keep their existing wire encoding. There are no changes to PHY, AES-GCM keys, nonce reservation, duty budget, NVS keys or HA custom cards. A node not exporting Select uses the alpha6 descriptor format with the same bytes; Select itself requires `extended_catalog: true` and authenticated discovery. No YAML changes are mandatory.

## Native Select

The existing `export_actuators` allowlist applies. The automatic catalog includes ordered options (1–32 unique, nonempty UTF-8 strings, at most 64 bytes each). The total catalog remains bounded at 32 entities and 1280 bytes. The descriptor uses entity kind 6 and contains the ordered option strings. A full or delta state represents the selected option by one byte (0-based index; 255 means unavailable). The virtual ESPHome API exposes message types 52, 53 and 54 with the actual string options. The radio command uses operation 18, the schema fingerprint, entity index and an integral option index in the existing authenticated control envelope. Both ends validate the requested option; the node checks its live option list against the frozen catalog before reading state or dispatching a command. Runtime option-list changes are not supported: the state becomes unavailable and commands are rejected until the node restarts with a new catalog. The gateway does not optimistically update the state. Duplicate command protection remains unchanged.

## Event thresholds

`event_thresholds` is an optional list of exported numeric sensor Object IDs and positive absolute thresholds in their native units. A configured threshold also opts the sensor into early updates. Threshold comparison uses the most recent snapshot as reference, not the immediately preceding local sample, so gradual changes can accumulate. Unlike precision rounding, a threshold uses the actual transmitted float values. Non-finite/finite transitions still trigger. `gps_min_distance` is an optional distance in metres (0 disables it). With a positive threshold, exported numeric `latitude` and `longitude` are required; the pair is compared using Haversine distance. Individual coordinate event triggers are superseded, and individual coordinate thresholds are rejected as ambiguous. Loss/reacquisition of a valid coordinate pair also triggers. Keep `nmea_fix_guard: true` on the reference tracker.

The shared minimum event interval, airtime budget, association and migration guards still apply. Thresholds affect early-update triggers only: a periodic full-state snapshot, a command-triggered snapshot or an update triggered by another entity may still carry sub-threshold readings. The delta algorithm continues to select all actually changed values if the resulting payload is smaller. GPS is float32 on the existing wire format; this is not a high-precision navigation or anti-jitter filter. Movement between samples can be missed; select a threshold and event interval appropriate to your GNSS accuracy and airtime budget. Thresholds and GPS policy are optional and disabled by default; Select states participate in early updates by default.

## Qualification

See `tests/host-results.txt` for actual host command results. The C++ tests cover malformed descriptors and commands, invalid states, option list and schema binding, native protocol message types, compact/delta codecs and thresholds. The transport simulation covers local and remote Select changes, lost receipt, invalid and changed option list rejection and numeric/GPS event gating. No complete ESPHome target build, physical RF or live HA validation was performed for this release. The native Select methods were checked against ESPHome 2026.11.3 source; the host simulation uses local stubs.

## Deployment

Upgrade gateway first, then nodes. Preserve NVS, secrets and existing radio settings. Use `select-thresholds-test.example.yaml` as a merge example, not a standalone configuration. Verify the actual Object IDs in `ENTITY_EXPORT` logs. The next phase can address Light, then Cover and Climate as separate typed command/state designs.
