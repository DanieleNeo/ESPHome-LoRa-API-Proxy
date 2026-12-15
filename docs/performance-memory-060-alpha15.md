# 0.6.0-alpha15 — Performance & Memory Optimization

## Scope

Baseline: alpha14. The release optimizes host-tested allocation and copy hot paths; it does not add entity families or change RF bytes, cryptographic parameters, duty-cycle policy, YAML, or persistent formats. Backward compatibility is not a requirement; there is simply no efficiency gain from changing the wire representation in this milestone. All physical qualification remains deferred.

## Implementation

- `schema_fingerprint(const Snapshot&)` serializes canonical neutral state bytes directly from const metadata, replacing the full clone-and-zero algorithm. Trait checks precede neutral serialization. The canonical bytes (including Climate unavailable sentinel) and FNV fingerprint remain identical. Duplicate ID/option checks use bounded linear scans, light-mode uniqueness uses a 64-bit bitmap. This is a bounded small-catalog tradeoff, not a general-purpose hash table.
- Descriptor decoding reserves the validated field count and option count; duplicate IDs are checked against already-decoded fields without allocating tree nodes. Failed decoding still leaves the accepted descriptor unchanged.
- On compact/delta updates, the gateway can reuse its existing virtual entity metadata, since the decoder reconstructs the state from the accepted descriptor. Full descriptors and nonmatching metadata shape retain the full validation/comparison path. Listener readiness and replay-watermark commit still precede state publication; the accepted snapshot is moved into the peer context.
- Each Assembly uses one contiguous buffer instead of eight vectors. Authenticated fragments are copied directly to offset `index * CHUNK`. The final fragment length determines actual output length. On completion the buffer is transferred to the caller; duplicates, expiry, out-of-order delivery, peer binding and replay semantics are preserved. A single fragment reserves only its actual length. An incomplete multifragment message can reserve its maximum length earlier than before, up to 1280 bytes per peer; abandoned assemblies can retain their allocated capacity until reused/reset.

## Reproducible benchmark

`python tests/benchmark_memory.py /path/to/alpha14 /path/to/alpha15` compiles the same C++ source against both trees. `tests/memory-benchmark.txt` contains actual measurements, with elapsed time median of five host runs (GCC 14.2, x86-64 Linux, -O2). The custom allocation counter measures requested C++ heap bytes, not allocator overhead, fragmentation, total process RAM, stack or ESP32 heap. Counts are deterministic for the fixtures; timing depends on machine load.

| Case | Alpha14 allocations / iteration | Alpha15 | Peak extra heap alpha14 | Alpha15 |
|---|---:|---:|---:|---:|
| 32 sensor fingerprint | 45 | 12 | 15736 | 3256 |
| 21 mixed entity fingerprint | 43 | 11 | 9707 | 1632 |
| 32 sensor descriptor decode | 38 | 1 | 16832 | 10496 |
| Delta encode + decode, 32 sensors | 144 | 45 | 15764 | 10524 |
| 8 peers × 8 fragments, sequential completion | 96 total | 8 total | 11336 | 1280 |
| 8 simultaneously retained 32-field descriptors | 304 total | 8 total | 90304 | 83968 |

Assembly object size: 232 -> 72 bytes on host. Completed sequential assembly workload retains 9416 -> 0 dynamic bytes in the peer assembly objects. Separate test_alpha15 interleaves eight in-flight assemblies with tail-first, duplicate, replay and subsequent one-fragment updates. This is not a full eight-node network or target memory qualification. The eight retained descriptors alone still require 83968 requested bytes in both builds; Field and virtual Entity are not yet split into metadata and state. Full gateway RAM includes other structures and ESPHome/Wi-Fi. Do not extrapolate host bytes directly to ESP32.

Median elapsed for 10k 32-field fingerprints: 75749 -> 45784 us; 10k mixed fingerprints: 49618 -> 25329 us; 1k descriptor decodes: 5804 -> 4196 us; 1k delta encode/decode cycles: 23591 -> 14890 us. Not a real-time guarantee.

## Qualification

- Complete host C++ suite, including 51 unchanged golden records plus explicit alpha13 layouts: exit 0.
- Complete real gateway/node C++ radio simulations: legacy synchronous and native async, both exit 0.
- New tests: all 13 entity kinds, 2000 randomized state/metadata fingerprints against former algorithm, malformed metadata, 8 simultaneous assemblies, tail-first reception and duplicates. ASan/UBSan on this dedicated test passed.
- Optional node domain host syntax variants, distribution YAML parity, policy, airtime type portability and RF bench parser checks passed.
- Target ESPHome compile, actual free/minimum heap, largest free block, stack/flash, eight-node network operation, hardware RF and HA qualification still pending. ESPHome executable absent in environment.

## Follow-up

Consider separating immutable metadata from compact state, using cached schema fingerprints only with a clear invalidation invariant, and removing polling-time Field copies. Profile on target before making further tradeoffs. The current patch intentionally does not claim zero allocations or lower total firmware RAM. Text, Water Heater, advanced Climate and Fan presets remain open from alpha14; carry them into post-consolidation planning.
