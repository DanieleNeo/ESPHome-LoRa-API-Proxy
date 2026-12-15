# 0.6.0-alpha11 — Generic Entity Engine & Adapter Registry

## Scope

First-stage, wire-preserving refactoring of the alpha10 implementation. No new entity families or transport formats. The ten previously implemented families and their capability limits remain unchanged. The refactoring is local-development only until cumulative physical qualification.

## Shared registry

`components/lora_api_wire/entity_schema.h` declares a constexpr schema table for Numeric, Binary, Text, Switch, Button, Number, Select, Light, Cover and Climate. Each entry declares the existing kind ID, state encoding, trait encoding, command operation (if writable), extended-catalog requirement, default event policy, and native ESPHome discovery/state/command message IDs. Compile-time checks reject duplicate IDs and inconsistent state/command declarations. Unknown kinds or commands are rejected.

```mermaid
flowchart TD
  A[ESPHome domain adapter: read / apply] --> B[Frozen catalog and bound runtime adapters]
  S[Shared constexpr entity schema] --> B
  S --> C[Common descriptor and state codec]
  B --> C
  C --> D[Full / delta / fragmentation / authenticated radio]
  D --> E[Gateway reconstruction]
  S --> F[Native API message mapping and validation]
  E --> F
  F --> G[Home Assistant]
```

### Responsibility boundaries

- `entity_schema.h`: kind/operation/native IDs, state comparison, default event policy.
- `control.h`: generic trait and state codec dispatch according to the registry; existing per-format range and capability validation remains.
- `delta.h` and `event_updates.h`: shared comparison engine, with separate raw versus rounded numeric comparisons. Periodic/delta behavior remains unchanged.
- `entity_adapter.h`: type-erased read and optional apply callbacks. The node sorts the metadata and adapter together, then binds the resulting vector to the frozen catalog index. It checks read/write binding consistency and command kind before dispatch. Manual sensor mapping remains read-only. No separate actuator maps or object-ID search on dispatch.
- `proxy_protocol.h`: native discovery/state message IDs sourced from registry; a common native request parser delegates to domain-specific Protobuf parsers. Select string resolution and reserved gateway controls keep their existing semantics.
- `lora_api_gateway.cpp`: lookup by entity key, schema-driven command match, capability validation, existing queue, receipt and STOP behavior.

## Why not an arbitrary property-level wire format yet?

Legacy layouts are already compact. Light/Climate fixed blocks, Cover packed value, Select index and Number limits still require their specific codecs; ESPHome still has different domain registration methods and native calls (`LightCall`, `CoverCall`, `ClimateCall`). Alpha11 centralizes the common dispatch rather than introducing a TLV property envelope or a transparent Native API tunnel. `Field` and the virtual API cache are still concrete typed records. New domain-specific adapters and any genuinely new representation still need code and tests. A future property-schema redesign can be evaluated independently with explicit versioning and airtime measurements. No per-property delta is introduced here.

## Compatibility and qualification

- Same YAML, keys, NVS, frame header, catalog limits, operation numbers, descriptor/full/delta encodings, event intervals, authentication and airtime policies. Version strings change to alpha11.
- `tests/entity_wire_fixture.cpp` was compiled against the unchanged extracted alpha10 archive and the refactored headers. `tests/entity-wire-alpha10.golden` captures 54 labeled records including the extended descriptor of all ten families, missing states, legacy typed and numeric layouts, fingerprints, full and delta payloads, seven actuator commands, and native API entity messages. `tests/run_host_tests.py` automatically checks the golden records byte-for-byte; this is fixture compatibility, not exhaustive RF interoperability.
- `tests/test_alpha11.cpp` covers registry lookup, cross-kind command rejection, legacy limits, unknown types, shared event/raw comparison and native request dispatch. `tests/run_node_variants.py` tests host syntax with optional domains disabled or Numeric only.
- See `tests/host-results.txt` for actually executed local checks. ESP32 target compilation, physical RF/HA, memory/flash impact, mixed firmware sessions and cumulative hardware tests remain pending.
- No download or installation is required at this stage. At user request generate a cumulative patch from the confirmed user baseline, not simply from alpha10. Keep alpha8 as the last hardware-confirmed baseline.

## Next: alpha12

Adaptive compression independent of entity kinds. Negotiate supported codecs, compress before fragmentation and authentication, use the uncompressed payload when airtime is not improved, enforce strict output bounds and preserve legacy interoperability. Measure CPU, RAM and airtime tradeoffs; no compression is enabled in alpha11.
