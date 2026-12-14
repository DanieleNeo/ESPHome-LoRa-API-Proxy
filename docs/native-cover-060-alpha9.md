# 0.6.0-alpha9 — Native Cover entities

## Scope

Authorized automatic discovery of native ESPHome Cover entities, using the existing authenticated catalog, full-state and delta transport. Gateway first, then nodes. No required configuration changes, NVS erasure, key changes, radio-policy changes or frontend changes. A Cover requires `extended_catalog: true` and an explicit Object ID in `export_actuators`. Existing alpha8 frames retain their encodings; an old gateway cannot interpret a catalog with kind 8. This release adds no operational compression.

## Wire contract

- Entity kind 8. One byte of traits follows the common decimals byte in the extended descriptor: bit 0 assumed state, 1 position, 2 tilt, 3 stop, 4 toggle, 5 stop tilt. Reject reserved bits and legacy descriptors containing Cover.
- Typed state: three bytes, position (0–100), tilt (0–100), current operation (0 idle, 1 opening, 2 closing). 255 denotes unavailable position/tilt. Quantization to the nearest percentage point. An unsupported tilt is transmitted as 255. Internally the three bytes are stored in the existing scalar slot as an exactly representable 24-bit unsigned integer (not an IEEE float interpretation of the three bytes). This reuses delta comparisons and event detection; it is not a new general entity schema.
- `SetCover` operation 20 uses the existing 28-byte actuator plaintext and schema fingerprint. The argument is an exact integer represented as float32: low byte flags (1 position, 2 tilt, 4 stop, 8 toggle, 16 stop tilt), next byte position, high byte tilt. Unselected values must be zero. STOP/STOP_TILT may be combined, but not with motion or toggle. Toggle is exclusive. No change to prior actuator formats. Values and traits checked on both endpoints, including checking current local traits against frozen descriptor. `position=0` or `100` works even without arbitrary-position support.
- Native API IDs: list 13, state 22, command 30. ESPHome 2026.11.3 API and Cover interfaces reviewed. Current HA Cover uses position percentages and rounds numeric state; no missing-state flag is present. For invalid/missing required position/tilt, omit the state from subscription and close current virtual connections on a dirty unavailable transition (briefly affects other entities of that node). Unsupported tilt is sent as 0 only in the native API and not advertised as supported. The radio state retains its 255 sentinel. No fabricated position is sent. Mixed legacy and modern command flags are rejected.

## Motion and STOP

The node invokes `CoverCall` and the underlying ESPHome cover component controls the hardware locally. The gateway does not simulate motion or publish optimistic position changes. Motion state/position/tilt use the ordinary event interval, plus the existing immediate post-command snapshot. Fast changes may coalesce; this is state synchronization, not an event journal. STOP/STOP_TILT move to the front of the same peer's command queue, remove pending movement/toggle for that cover (both axes, conservative cancellation), and can occupy a fifth reserved slot when four ordinary jobs are queued. Do not alter authenticated in-flight commands. The queue is still bounded; five queued jobs may block an additional stop. A new motion command submitted after STOP is a new intent. Round-robin peer scheduling, receive/ACK priority, airtime policy, monitor/migration rejection, timeout/retry and authentication remain unchanged.

**Remote STOP is not an emergency stop.** A lost RF link, unavailable airtime, monitor, queue saturation or existing in-flight command can delay or prevent it. Never rely on the link for motor safety; use local limits, interlocks, obstruction detection and any required independent stop mechanism. A receipt means the local call was dispatched, not that a physical actuator stopped.

## Test configuration

`cover-test.example.yaml` uses only logging actions and a 60-second local time-based motion. Merge the `cover` list and append `test_cover` to the existing export list. Try open, close, intermediate position and STOP. With event updates enabled, observe the operation and position; state updates remain subject to the minimum interval and link budget. The example has no tilt feature; test tilt separately on a suitable template or physical test bench. It does not configure any GPIO or motor.

## Sources

- https://raw.githubusercontent.com/esphome/esphome/2026.11.3/esphome/components/api/api.proto
- https://raw.githubusercontent.com/esphome/esphome/2026.11.3/esphome/components/cover/cover.h
- https://raw.githubusercontent.com/esphome/esphome/2026.11.3/esphome/components/cover/cover_traits.h
- https://esphome.io/components/cover/time_based/
- https://raw.githubusercontent.com/home-assistant/core/dev/homeassistant/components/esphome/cover.py

Host qualification includes real codec and simulated firmware, not target ESP32 build or physical RF/HA qualification. See `tests/host-results.txt` for executed results. Compression and entity abstraction study: `entity-abstraction-compression-060-alpha9.md`.
