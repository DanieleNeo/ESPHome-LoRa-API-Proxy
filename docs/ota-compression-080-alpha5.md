# Firmware Compression — 0.8.0-alpha5

## Scope and design

This host foundation uses independent sectors of at most 4096 decoded bytes. The offline encoder chooses raw LZ4-HC (level 12) only when it saves more than the five-byte record header; otherwise it stores raw data. The decoder is a standalone bounded implementation of the [LZ4 block format](https://github.com/lz4/lz4/blob/dev/doc/lz4_Block_format.md), not the frame format. It needs no dictionary, library or dynamic allocation on the decoder side, validates input/output bounds, offsets, extensions and terminal literal constraints. It decodes into the existing TransferReceiver buffer before any storage write. No change to the signed manifest: it identifies the **original application image**, not the compressed container. Existing checkpoint and image verification remain unchanged.

`receive_packed(offset, codec, p, n, storage)` accepts only the current decoded sector offset on an already authorized receiver, rejects partially received ordinary chunks, and uses the existing write-then-checkpoint path. After a storage error, reopen with the original manifest and durable checkpoint. Malformed input does not write or advance the checkpoint; final SHA-256 is mandatory. The input must be assembled/authenticated by the caller; this is not yet a new radio message or a live update interface. A future compressed-fragment assembler will need up to 4096 additional bytes or an alternative streaming approach. No code selects the boot partition.

## Offline container v1

All lengths little endian. Header: 8 ASCII bytes `LAPCMP01`, original length u32. Repeated records: decoded length u16, stored length u16, codec u8 (0 raw, 1 LZ4 block), followed by exactly stored length bytes. Record lengths must match the expected sector and final remainder. No index: scan record headers or build an index on the sender. An implementation consuming the container must validate all record lengths, reject trailing data and validate original image size against the signed manifest. Package metadata is not an independent authorization mechanism. A package can be 5 bytes per sector plus 12 bytes larger than raw; the raw fallback avoids payload expansion, not metadata overhead. The test reader validates the framing and signed receiver validates output identity. Production container ingress remains open.

```
python tools/ota_compress.py --image firmware.bin --out firmware.lapcmp
```

Python `lz4` or installed `liblz4` is required on the packing machine; no new target library. Sign the original binary using `tools/ota_manifest.py`.

## Benchmark

`python tests/benchmark_ota_compression.py` uses a stripped Linux executable built from `entity_wire_fixture.cpp` (72,200 bytes in this run), a synthetic mixture of repetitive and random sectors, and a random 1 MiB image. Each algorithm independently compresses 4 KiB sectors and uses the same raw fallback and record overhead. LZMA2 dictionary 4 KiB; raw DEFLATE window 4 KiB; Zstandard level 19; LZ4-HC12. Encoding milliseconds are host observations and not target decode measurements. No ESP32 application image was available. LZMA2 and DEFLATE outperform LZ4 on the executable; LZ4 is selected as the first bounded, dependency-free decoder, not as the definitive compression-ratio winner. Existing snapshot LZSS is restricted to 1280-byte descriptors and was not benchmarked as a 4 KiB codec; Heatshrink was not evaluated. See CSV for measured sizes. Do not equate container reduction with airtime reduction until radio framing is defined.

## Qualification

`python tests/run_ota_compression.py [--sanitize]` creates an ephemeral P-256 signing key, signs a 1 MiB + 37 byte synthetic image, generates the package, and reconstructs it with the C++ receiver. It tests recovery after checkpoint failure, 37 receiver reopens, raw fallback, mixed input rejection, final SHA-256 and corruption rejection. It compares 6000 random/pattern blocks to the reference liblz4 compressor and checks 20000 malformed inputs with ASan/UBSan. Receiver size remains 4176 bytes on host. Target build, physical flash/RF, compressed wire framing, individual credentials, exclusive OTA owner, persistent release floor and operational FAST remain gates. The runtime airtime ledger and ordinary priority from alpha4b are unchanged.
