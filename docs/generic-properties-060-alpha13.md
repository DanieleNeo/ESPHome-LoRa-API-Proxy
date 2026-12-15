# 0.6.0-alpha13 — Generic Property Serialization

## Scope and design

Alpha13 introduces a shared fixed-width property-mask engine used for both composite state deltas and sparse composite commands. The generic engine operates on canonical byte sequences; typed ESPHome adapters still acquire/validate values, and full state and trait codecs remain specific to the entity. It does not claim a dynamically extensible property model, generic trait serialization, or new entity families. All ten previously supported families remain supported. No new YAML parameters are required.

`components/lora_api_wire/property_schema.h` defines compile-time property widths, generic selected-property encoding/decoding, and the differ/merge engine. Multi-byte scalar properties are atomic. The caller validates reconstructed composite states with the existing typed decoder before committing a reconstructed snapshot. Invalid masks, truncation, surplus bytes, wrong catalog fingerprints and wrong acknowledged baseline sequences are rejected. The output snapshot is not replaced on failure.

## State delta wire format

The new marker is `00 FA` (alpha12 `00 FB` is no longer accepted). Followed by little-endian catalog fingerprint (u32), acknowledged base sequence (u32), catalog-sized entity bitmap (1–4 bytes), and values in ascending entity-index order. Scalar types retain their previous typed value encoding; Button has no state. Composite types insert a little-endian property bitmap before selected values, in ascending property order.

| State layout | Property order (width in bytes) | Mask bytes | Full bytes |
|---|---|---:|---:|
| Light | mode(1), on(1), brightness(1), color brightness(1), R(1), G(1), B(1), white(1), cold white(1), warm white(1), mired(2) | 2 | 12 |
| Cover | position(1), tilt(1), operation(1) | 1 | 3 |
| Climate | mode(1), action(1), current(4), target/low(4), high(4) | 1 | 14 |

Masks must be nonzero and contain only declared bits. Full snapshots and descriptors are unchanged. The adaptive optimizer introduced in alpha12 still compares full/delta and compressed/uncompressed candidates by modeled airtime (byte count as tie-breaker in the full/delta selection). A dense composite delta can be larger than its full state; the optimizer may choose full state instead. Compression is not applied separately per property. The selected payload is frozen for retries, fragmented, authenticated and encrypted exactly as before. No change to nonce, replay, catalog binding, sequence, ACK, regulatory policy or durable airtime design.

## Sparse composite commands

Light and Climate use plaintext command marker `03` instead of `01` with the same 28-byte actuator prefix otherwise. The outer RF frame header and cryptography are unchanged. The new property layout replaces fixed 46-byte Light/14-byte Climate extensions. Other control messages remain unchanged. The old composite command marker/layout is rejected. Commands are still atomic and authenticated; authorization and capability validation remain in place. Malformed commands are rejected before sealing, and omitted fields decode to zero defaults without becoming active commands.

- Light: u16 property mask, then selected properties in flag order: on(u8), brightness(f32), RGB(3×f32 as one group), white(f32), CT(f32), transition(u32), color brightness(f32), mode(u8), cold white(f32), warm white(f32).
- Climate: u8 mask, then mode(u8), target(f32), low(f32), high(f32) if present. Existing single/dual target semantic rules still apply.

## Reproducible size and airtime examples

`tests/test_alpha13.cpp` constructs sample payloads via the actual C++ codec. State delta examples use a three-entity catalog and a one-byte entity bitmap. Command sizes are plaintext including control prefix, excluding 34-byte RF header/tag. Airtime is the project's model at SF9/BW125/CR4/5/P8, includes RF overhead and budget margin, excludes ACK, retries and inter-packet gaps; not RF measurements.

| Sample | Alpha12 B | Alpha13 B | Alpha12 ms | Alpha13 ms |
|---|---:|---:|---:|---:|
| Light brightness state | 23 | 14 | 360 | 319 |
| Cover position state | 14 | 13 | 319 | 319 |
| Climate current temperature state | 25 | 16 | 380 | 339 |
| Light ON/OFF command | 74 | 31 | 605 | 401 |
| Light brightness command | 74 | 34 | 605 | 421 |
| Light ON+RGB+brightness+transition command | 74 | 51 | 605 | 503 |
| Climate mode command | 42 | 30 | 462 | 401 |
| Climate target command | 42 | 33 | 462 | 421 |
| Climate mode+target command | 42 | 34 | 462 | 421 |

The RF symbol quantization explains unchanged modeled airtime in the Cover example. Small deltas generally remain uncompressed. Results depend on actual catalog and PHY.

## Qualification

The property-engine tests exercise all 3,123 nonzero bitmap combinations across the five declared layouts (2,047 Light, 7 Cover, 31 Climate, 1,023 Light-command, 15 Climate-command) including structural truncation. Semantic command tests cover 1,023 Light masks and 9 valid Climate masks, with the six conflicting Climate combinations rejected by the encoder. Tested unavailable/recovered states, reconstructed invalid values, high-only Light mask, atomic multi-byte properties, old marker rejection, 20,000 malformed delta inputs and ASan/UBSan. Both real gateway/node C++ simulations (fake ESPHome/radio, OpenSSL AES-GCM) pass a dedicated 15-entity mixed-catalog test: Light/Cover/Climate property deltas selected with exact sizes, lost delta ACK, unchanged properties preserved. All other local host suites completed; the aggregate host command timed out after the Climate test and its remaining cases and golden check were run separately. Golden fixture compares 51 unchanged alpha10 records and three explicitly changed records. This is a regression sample, not a compatibility guarantee. See `tests/host-results.txt` for outputs and `tests/property-benchmark.txt` for sizes.

## Deployment and next work

Development-only release; backward compatibility is not required. Upgrade gateway and all nodes together in the later cumulative deployment, not now. No required YAML/NVS change; retain keys, policy and persistence. ESPHome/ESP32 target build, actual memory/latency/airtime and RF/HA operation remain pending. See `hardware-qualification-060.md`. Future extensions can reuse these fixed-width property layouts and masked codec; domain adapters, traits and semantic validators remain required. Variable-length compound properties and dynamic schemas are future work. Next: additional entity types using the common engine.
