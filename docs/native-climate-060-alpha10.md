# 0.6.0-alpha10 — Native Climate entities

## Scope

The gateway presents authorized native climate entities through the virtual ESPHome API. This release adds HVAC mode, current temperature, single or paired target temperatures, HVAC action, temperature unit, visual limits, and target/current display steps. Climate families retain local regulation; the LoRa proxy never drives HVAC relays or implements a thermostat control loop.

Fan speed/mode, swing, presets (including custom presets/fan modes) and humidity are intentionally not advertised or accepted yet. A device supporting those functions can still export its core climate interface. Complete feature parity is a future task after the generic entity engine. Visual temperature limits are used as conservative remote command bounds, not as equipment safety limits; visual step is display metadata, not a physical interlock.

## Wire contract

- Extended catalog kind `9`, with 19 bytes of climate-specific metadata: supported modes bitmask (1), supported feature mask (1), temperature-unit enum (1), four little-endian float32 values (minimum, maximum, target step, current step).
- Feature bits: current temperature (1), supports dual target (2), requires dual target (4), action (32). Either dual bit selects low/high target semantics, matching ESPHome's union-backed target representation. Modes 0–6 retain ESPHome enumeration values.
- State: 14 bytes (mode, action, three little-endian float32 values: current temperature, target/low, high). A canonical NaN represents an unavailable temperature; mode 255 followed by thirteen zero bytes represents an unavailable entity. Catalog fingerprints exclude state.
- State comparator is bytewise (canonical NaN and signed zero); event scheduling, periodic full states, delta and acknowledged baseline recovery reuse the existing machinery. The event minimum interval is shared, so rapidly changing current temperatures can trigger additional updates within the existing airtime budget.
- Command operation `21` extends the existing 28-byte actuator envelope by 14 bytes (presence mask, mode, target, low, high float32). Total plaintext 42 bytes; 76 bytes including the existing 34-byte RF overhead. One atomic `ClimateCall` is performed per accepted command. Unsupported modes, capability mismatches, out-of-range values, non-finite targets, mixed single/dual targets and inverted ranges are rejected. Partial low/high commands are checked against the live counterpart on the node. AUTO plus target adjustment is rejected. Capability changes after boot invalidate matching commands; restart to re-export traits.
- Native API message IDs 46/47/48 (info/state/command). Missing state is explicitly published. Existing schema keys, packet headers, authentication, durable airtime, session replay and command receipt semantics are unchanged. A receipt indicates dispatch to ESPHome, not physical completion or verification of HVAC state.

## Upgrade and configuration

Upgrade the gateway first, then nodes. Older nodes without Climate retain their existing encoding. An older gateway cannot interpret a catalog containing kind 9. `extended_catalog: true` and explicit `export_actuators` authorization are required for Climate. No gateway YAML changes are needed. Do not erase NVS. Maintain the existing regulatory radio policy. `climate-test.example.yaml` adds two virtual thermostats (one internal shared sensor), requiring no GPIO or real heating equipment. Merge lists, retain existing settings, and append `test_climate_heat` and `test_climate_dual` to authorized actuators. Remove optional older synthetic test sensors if catalog capacity is reached.

## Qualification

Local codec tests and synchronous/asynchronous transport simulation are separate from ESPHome target build and physical RF/HA validation. See `tests/host-results.txt` for exact current results and `hardware-qualification-060.md` for the pending cumulative session. Source interfaces checked against ESPHome 2026.11.3 (`climate.h`, `climate_traits.h`, `climate.cpp`, `api.proto`); host simulation uses mock entities rather than the real thermostat component.
