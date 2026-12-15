# 0.8.0-alpha7d — Firmware Management & Cooperative Ownership

Development increment; no public OTA deployment, target compilation or activation.

## Persistent bundle and bounded reads

`tools/ota_bundle.py --manifest firmware.manifest --image firmware.bin --base old.bin --out tracker.lapbundle` builds full and optional exact-base delta packages using existing 4 KiB independent LZMA1/delta records. Omit `--base` for full only. The tool checks the target image length and SHA-256 against the manifest; cryptographic authorization happens on bundle opening and again at the node. It publishes locally using a temporary file, file fsync, atomic rename, and POSIX directory fsync. No signing key is needed for bundling and none is stored in the container. This is a local filesystem format, not a network upload service.

`LAPBND01`: 8-byte magic, little-endian u32 full package length, u32 delta package length, 192-byte signed manifest, full package, optional delta. Strict bounds and exact total size; reject invalid signature, board, target, capacity or release floor. Full package must have no base, delta must have a base. The signed manifest authenticates the reconstructed target, not individual compressed representations. Malicious encoding or corruption must not enable an unverified image; the existing final SHA-256 is mandatory. The storage publisher must be trusted, and no in-place modification of an open bundle is allowed.

`PackageSource` is a bounded random-access interface. `FilePackageSource` owns an open stdio file, with caller-configured size cap; `PackageSlice` bounds the two package views. `UpdatePackage` reads headers, indexes records and loads only requested chunks, with no image-sized buffer. `PackedSendRuntime::arm_bundle` pins the authorized bundle (and thus the file) until sender destruction. A new publication can replace the pathname on POSIX without changing the open sender's source. Filesystem backend must provide this behavior or prohibit replacement while pinned. Single-threaded scheduler use only; no concurrent stdio operations. Read errors halt sender rather than send an empty fragment. A memory-backed source remains for existing tests, borrowing immutable lvalue bytes. This API does not mount gateway VFS, manage upload credentials, select filesystem partition, implement network upload or schedule transfers automatically.

## Running image identity

`Esp32RunningImage` uses `esp_ota_get_running_partition()` and reads only the known exact image length supplied from trusted installed metadata. The 512-byte hash buffer is independent of firmware size. Bounds, APP type, partition continuity, read errors and SHA-256 result are checked. `identify` also authorizes the installed signed manifest against the trusted installed release and compares the SHA-256 actually read from flash before accepting the identity. The base is read-only. Existing `DeltaBase` still requires exact size and hash before decoding COPY instructions. Unknown metadata means full fallback; do not infer length from partition capacity, version or padded data. Persistent installed manifest/release metadata and identity advertisement remain separate integration work. Target API tested against stubs only.

## Cooperative ownership

`OtaOwnership` is an atomic single-owner arbiter with move-only RAII lease. Raw and packed staging adapters must receive the same device arbiter, and acquire before storage open; the lease is released after endpoint teardown, including failed arm and fault/disarm. Other OTA and boot writers can request mutually exclusive leases. It is not a global IDF flash mutex. All other writers (native ESPHome OTA, web OTA, serial/maintenance, boot activation) must cooperate or be disabled during LoRa staging. Direct low-level storage remains a trusted internal API; no public OTA entry point or reboot is enabled. No forced lease release while a writer is active.

## Qualification

See the accompanying actual host log. Existing individual authenticated radio sessions and airtime ledger remain unchanged. The packed host regression uses the file-backed bundle for interrupted/resumed delta and full fallback; verifies immutable source across POSIX atomic replacement, manifest authorization and size bound. The flash stub regression tests the actual running-image adapter and cooperative staging ownership. Real target build, SDK decoder, filesystem mount and authenticated PC-to-gateway publication, runtime ownership wiring, installed-image metadata, durable release floor and boot validation remain open.
