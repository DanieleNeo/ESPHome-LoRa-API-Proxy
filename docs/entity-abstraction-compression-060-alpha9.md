# Entity abstraction and adaptive compression — alpha9 design study

## Current design and future direction

Sensor is already a general numeric entity; hardware-specific sensors require no additional proxy code. The different ESPHome native families (Light, Cover, Climate, etc.) have different API messages, metadata, state shapes, validation and native calls. The protocol is already abstracted around Field/Snapshot, typed state encoding, generic authenticated fragmentation, retry, ACK, replay watermarks, delta base and durable airtime. The node collects typed readers and command handlers; the gateway exposes its independent registry via the native API. However, type-specific branches and members are distributed among the codec, node and gateway. The current compact formats are intentionally optimized for LoRa.

After Climate, propose a versioned adapter registry and schema-driven typed property representation. Factor shared metadata, reading, validation, command dispatch, serialization, dirty-state comparison and native API message mapping into independent adapters. Prefer fixed schemas and compact presence bitmaps, avoid repeating property names/IDs in every state message. Preserve prior wire compatibility through adapters, qualify resource bounds and multi-node workloads. Code generation from the pinned ESPHome api.proto could reduce repetition in native API adapters, but generic Protobuf tunneling alone does not solve local command semantics, event coalescing, authorization or LoRa airtime constraints. Keep native entity behavior and independent radio transport. Further entity families follow the refactoring. No refactoring of the core entity engine is implemented in alpha9.

## Compression experiment

Run `python tests/benchmark_compression.py` with g++ and Python standard libraries; optional `lz4` Python package. Actual C++ production codec produces deterministic **synthetic** fixtures, no personal telemetry or RF captures. Compare raw LZMA1 (4 KiB dictionary), XZ (preset 0), raw DEFLATE, LZ4 block. Add hypothetical 3-byte compressed envelope to every compressed result; raw has no additional overhead. For each fixture, confirm decompression yields exact bytes. Model SF9/BW125/CR4/5/P8 airtime including 34 bytes per 160-byte fragment and 10 ms margin per fragment, excluding ACK, retries and CPU. These are size measurements and modeled airtime only, not ESP32 CPU, heap, energy or RF measurements.


```text
Synthetic codec fixtures; lengths include hypothetical 3-byte compressed envelope (codec ID + decoded length). No compression for raw fallback.
Sample | raw | XZ | raw LZMA1 (4 KiB dict) | raw DEFLATE | LZ4 block | best candidate | raw airtime ms | best airtime ms
tracker_descriptor | 292 | 279 | 214 | 211 | 246 | DEFLATE | 1867 | 1498
tracker_full | 39 | 99 | 54 | 45 | 44 | raw | 442 | 442
battery_delta | 18 | 79 | 30 | 22 | 23 | raw | 339 | 339
gps_battery_delta | 26 | 87 | 39 | 30 | 31 | raw | 380 | 380
32_descriptor | 1113 | 375 | 319 | 370 | 498 | LZMA1 | 6924 | 1990
32_full_varied | 135 | 199 | 140 | 143 | 140 | raw | 872 | 872
32_full_equal | 135 | 87 | 26 | 18 | 24 | DEFLATE | 872 | 339
```

LZMA1 is effective on a large repetitive descriptor (1113 -> 319 bytes; 7 -> 2 fragments), but increases the size of small deltas. Raw DEFLATE wins on some fixtures. Heatshrink remains a candidate for bounded embedded workloads; not benchmarked here. Avoid universal compression. Evaluate fixed-schema packing and per-property delta first, then optional compression when it reduces actual modeled airtime sufficiently to justify CPU/energy cost. Negotiate supported codecs on authenticated association; compress a complete serialized payload before fragmentation and AES-GCM; validate authenticated length and hard decoded-size limits before decompression; reject unsupported codec or invalid stream; preserve exact authenticated bytes across retry and fingerprint the uncompressed catalog. Keep raw fallback and no cross-packet dictionary dependencies initially. Any increase in decoded descriptor limits is a separate decision. OTA may benefit from block compression, with authenticated signed manifest, chunk limits, inactive partition, resume and rollback; benchmark real firmware and resource usage first.
