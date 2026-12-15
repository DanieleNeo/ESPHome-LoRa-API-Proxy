# OTA final consolidation — 0.8.0-alpha17 qualification candidate

## Status and scope

Both FIX4 compile-only ESP32-S3 configurations passed on the operator's Windows host using ESPHome 2026.11.3, ESP-IDF 5.5.6, Xtensa GCC 14.2.0. The Python/Python Noise test also passed. The candidate is a clean consolidation, not a deployed or hardware-qualified release. Runtime changes from FIX4 are restricted to deletion of inactive adapters, version display strings, and one comment. No radio protocol, signed manifest, LZMA1 raw with independent 4 KiB sectors and 4 KiB dictionary, delta format, active Noise server, or NVS format change.

| FIX4 compile-only measurement | Gateway | Node |
|---|---:|---:|
| Static RAM bytes | 134555 / 341760 | 60179 / 341760 |
| Application flash bytes | 943091 / 2359296 | 413195 / 1966080 |

## Native cryptographic interoperability

The operator supplied the pinned public archives. Their SHA-256 values match the supplied manifest; this detects corruption, not independent publisher authentication. Actual Noise-C 0.1.31 and ESPHome libsodium 1.10021.12 built using the pinned source archives and GCC/CMake. Python noiseprotocol 0.3.1 was installed offline into an isolated temporary directory. Normal and ASan/UBSan native interoperability passed on the FIX4 baseline. After removal of TLS code, the ASan/UBSan native test also passed with the production CLI, actual TCP loopback, signed bundle verification and byte-identical publication, rejection of wrong key/prologue, malformed/tampered/replayed records (same and across sessions), interrupted/invalid signed uploads, oversized application frames and forbidden opcode. Publication does not start a job. No insecure fallback. Native entropy uses sodium, not the ESP32 entropy hook; no hardware flash, RF, FreeRTOS scheduler, bootloader or watchdog was exercised by this test.

## Cleanup

Remove the old TLS listener/worker and certificate credential blob/storage (including the unused `lap_tls_keys` adapter), certificate tools and TLS-specific tests. Move the four remaining worker declaration stubs to `tests/ota_worker_stubs`. The active Noise adapter and its upload, authorization, lease, mailbox, and owner logic are unchanged. Retain the Mbed TLS cryptographic primitives used for signatures, radio AES-GCM/HMAC, and ESPHome's dependencies. Remove the obsolete `--protected-tls` preflight option; existing extra partitions are not automatically erased or modified. No secure provisioning writer is introduced. Historical development notes remain as historical records. The candidate does not include third-party archives, generated firmware, local secrets or private keys.

## Reproduction

```sh
python tests/run_ota_noise_native.py --deps /path/lap-noise-dependencies.zip --sanitize
```

The corrected Windows collector is in `tests/collect_noise_dependencies.ps1`. It caches public dependencies and retries downloads. Native test evidence is in the delivered logs. Use the complete candidate in a fresh directory, not an overlay that leaves removed files on disk. Keep the existing operational Git checkout and virtual environment separate. On the operator's Windows host, using the existing ESPHome 2026.11.3 environment:

```powershell
cd C:\lap-alpha17
$py = 'C:\lap-qual\.venv\Scripts\python.exe'
$esp = 'C:\lap-qual\.venv\Scripts\esphome.exe'
& $py tests/run_ota_target_build.py --esphome $esp 2>&1 | Tee-Object -FilePath qualification-alpha17-build.log
```

Do not flash the qualification fixtures. They use disposable credentials, assumed flash sizes, and false consent/health gates. Compile-only results do not authorize deployment. A clean final target rebuild on this candidate is required before promotion. Preserve the FIX4 logs and review actual physical flash/PSRAM, partitions, local consent, memory/watchdog/flash latency, RF and bootloader rollback before installation. No GitHub writes have been performed.

## Completed regression groups

33 successful executions with 311 PASS log lines (not a count of individual assertions). Includes the full general C++ suite, both synchronous/asynchronous RF simulator modes, manifest, LZMA, delta, supervisor, bank fault injection, native OTA controls, browser tests, target declaration-stub syntax, policy and distribution checks, and all three real native runs. First host/RF wrapper lacked final exit status; clean reruns returned zero. Physical/ESP32 candidate compilation remains open.
