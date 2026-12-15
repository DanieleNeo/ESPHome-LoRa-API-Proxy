# 0.6.0-alpha14 — Additional Native Entity Types (Fan, Lock, Valve)

## Scope and design

This development release extends the alpha13 schema and adapter registry to 13 entity families. Fan, Lock and Valve are deliberately grouped because their compact scalar/composite states and bounded commands fit the existing transport. Writable Text, Water Heater and extended Climate fields are deferred; Fan presets and the legacy Native API speed enumeration are also deferred. No required configuration changes for existing nodes; opt in each new actuator using `export_actuators` and an extended catalog with authenticated discovery. No physical actuator is used in the test fragment. The prior 32-entity / 1280-byte catalog bounds still apply.

The native message IDs and field mappings were checked against upstream ESPHome `dev` API definitions (`https://raw.githubusercontent.com/esphome/esphome/dev/esphome/components/api/api.proto`) and the native fan, valve and lock headers. The host mocks do not establish that the exact ESPHome 2026.11.3 target will compile; target compilation is a pending qualification item.

## Entity and wire layouts

| Entity | Kind | Operation | Native info/state/command | State bytes | Trait bytes |
|---|---:|---:|---|---:|---:|
| Fan | 10 | 22 | 14/23/31 | 3 | 3 |
| Lock | 11 | 23 | 58/59/60 | 1 | 1 |
| Valve | 12 | 24 | 109/110/111 | 2 | 1 |

- Fan traits: oscillation/speed/direction flags and unsigned 16-bit speed count (1–65535 when speed is supported). State: one byte holding on/oscillation/reverse flags, followed by LE16 speed. The speed is one atomic property, and the flags share a property to avoid extra bytes. Unavailable: `FF 00 00`. Speed-only property delta: 3 bytes including its nested bitmap, equal to a full fan state; flags-only delta: 2 bytes.
- Lock traits: assumed-state and open support. State uses the native enum values 0–7 (0 unknown). Unknown is decoded to unavailable. No PIN/code forwarding: a lock requiring a code cannot be exported; changed code requirement also prevents subsequent command execution. Lock command: 0 unlock, 1 lock, 2 open (only if advertised). The native enum's omitted default zero is accepted as unlock, only with a valid entity key and existing authorization.
- Valve traits: assumed-state, position support and STOP. State: position in integer percent (0–100), operation (0 idle, 1 opening, 2 closing). `FF 00` represents unavailable. Position and operation are separate properties; a single-property delta has two bytes including its mask, same as full state. The Native API does not expose Valve toggle, so this release does not expose it either.
- The three new operations use the existing 28-byte authenticated control plaintext (62 bytes after the RF header/tag). For Fan, the exact 24-bit packed argument holds a four-bit presence mask, three value flags and a LE16 speed; the argument remains exactly representable in float32. All selected parameters are applied in a single native FanCall. Valve reuses the bounded Cover command packing (position or STOP, no tilt/toggle); Lock uses a bounded integer enum.
- Full-state, property-delta, LZSS and airtime comparison continue to use the common engine; no changes to `delta.h`, compression, RF fragmentation, encryption, retry, durable epoch, airtime or NVS formats. New schemas use the existing shared registry with typed trait/state adapters; the native API and local semantics still require per-domain mapping. No old protocol compatibility is required for deployment, although prior golden fixtures are unchanged by this particular extension.

## Availability, safety and limitations

Fan and Valve Native API state messages have no missing-state flag. Suppress invalid values at initial subscription and disconnect the virtual API client on a dirty unavailable transition (as for Cover), rather than fabricate an OFF/closed position. Lock publishes the native unknown enum. Validate advertised capabilities both at the gateway and against live traits on the node. Valve STOP cancels queued movement for the same entity and is prioritized, but cannot preempt an already in-flight authenticated frame or bypass radio budget. It is not an emergency stop; local motor limits, interlocks and safety protections are independent of LoRa. Only use virtual locks/valves for initial physical qualification; do not use this prerelease proxy as the sole security or safety control for actual access or process-critical valves. A successful command receipt acknowledges execution of the native call, not physical completion.

## Reproduction and tests

`python tests/run_host_tests.py`, `python tests/run_transport_sim.py --backend legacy`, `python tests/run_transport_sim.py --backend async`, `python tests/run_node_variants.py`, `python tests/check_distribution.py`, `python tests/test_policy.py` and `python tests/test_rf_bench_parser.py`.

The first combined run reached the tool timeout after both simulation logs reached their final PASS and the host suite through alpha6. The remaining host cases (alpha7–alpha14 and golden fixture) were then run separately and exited zero. Dedicated alpha14 tests also passed with ASan and UBSan enabled. The native API and firmware adapter tests use stubs and simulated radio, not an actual LAN Noise handshake, physical RF or Home Assistant client. See `tests/host-results.txt` for the actual captured outputs. ESPHome/ESP-IDF compilation was not available. The YAML fragment was checked for syntax only and is pending ESPHome validation.

## Future work

Remaining domains and features: writable Text with bounded variable-length commands and explicit secret handling; Water Heater; Climate extensions (fan, swing, presets, humidity); Fan presets; remaining native domains based on requirements. Next planned performance and memory work should profile heap/stack, allocations and descriptor copying with the new 13-domain schema. Do not install intermediate builds; the cumulative hardware qualification and distribution remain suspended until requested.
