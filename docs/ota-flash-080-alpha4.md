# 0.8.0-alpha4 — ESP32 Flash Staging

## Scope and status

This increment implements an ESP-IDF staging storage adapter and a locally armed authenticated RX dispatcher, tested on the host with mocked ESP-IDF partition/NVS APIs and real OpenSSL cryptography. It is not a production OTA release. Existing node and gateway loops still reject OTA v5 frames; the ordinary airtime ledger and RF configuration remain unchanged. No OTA YAML option, boot selection, reboot or physical flash test is introduced. No target build is claimed.

## Storage adapter

`components/lora_api_wire/ota_flash_esp32.h` implements the alpha2 `TransferReceiver` storage contract. `open()` requires a valid running app, configured boot matching the running partition, a distinct nonoverlapping inactive OTA application partition, sector-aligned address and capacity, and current next-update selection. Checks are repeated at I/O admission. Caller must hold exclusive ownership for the entire staging session; competing ESPHome Wi-Fi/serial OTA, partition-table changes and other flash writers are outside this adapter's synchronization scope. A pending boot selection is refused. No API in this adapter selects the boot partition or activates an image.

- Write only the next uncommitted aligned 4096-byte sector, erase it, write the payload, then read back the original bytes in 256-byte pieces before advancing the checkpoint.
- `esp_partition_write` handles encrypted partitions; write sizes and offsets are multiples of 16. The short final tail is padded with 0xff and only the original image bytes are included in SHA-256. The mock checks alignment but does not implement physical flash encryption.
- Final SHA-256 is streamed in 512-byte pieces using the mbedTLS message-digest interface. Flash read failure or digest mismatch is not a verified image.
- The 44-byte alpha2 checkpoint is enclosed in a 68-byte NVS blob (`lap_ota_stage` / `checkpoint`): 4-byte format magic, 4-byte running address, 4-byte inactive address, 4-byte inactive size, 4-byte inactive subtype, 44-byte checkpoint, 4-byte CRC32. The embedded checkpoint binds the canonical signed manifest digest and committed offset. Both CRCs and the slot binding must pass. NVS is assumed trusted; CRC is corruption detection, not a MAC.
- Save initial zero checkpoint before any sector erase. After each sector, persist exactly the staged next offset; close on ambiguous failure, reopen and read the actual committed blob. Never rewrite a previously committed sector. A conflicting, stale, malformed or differently bound checkpoint fails closed; explicit local abandon/reset and post-activation cleanup are intentionally not implemented.
- The caller supplies the trusted installed release floor, pinned signer, board and MAC. Persistent floor provisioning and secure-boot/bootloader anti-rollback remain gates, not features of this release.

Reference: ESP-IDF Partitions API, https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/storage/partition.html (partition erase, encrypted-write alignment, read semantics). The actual ESPHome/ESP-IDF version and hardware must be qualified.

## Authenticated dispatch building block

`ota_staging_runtime.h` links `OtaSecureFrame`, `OtaReceiveEndpoint`, storage and crypto. The caller must locally arm with an externally owned valid node-side session matching the authorized target, a nonzero trusted installed release floor and exclusive storage ownership. Actual capacity replaces the caller's capacity. The 4 KiB receive window is heap allocated only while armed and the board identifier is owned by the runtime. No session key derivation context is recreated here. RX authenticates before calling the transfer endpoint; a status response is prepared as encrypted bytes for a future scheduler, not transmitted by the dispatcher. Disarm frees volatile transfer state; durable checkpoint remains. The caller owns session lifetime and must not recreate a secure frame using an identical key/epoch context. On unsafe slot/storage failure the next admission fails closed. No activation command is introduced.

## Qualification

`python tests/run_ota_manifest.py` and `python tests/run_ota_manifest.py --sanitize` include `test_ota_flash.cpp`. The new test uses an actual signed 8,229-byte fixture, mock NOR erase/program with 16-byte alignment, readback and atomic-or-ambiguous NVS commit. It verifies active/boot/overlap refusal, slot binding, corrupt NVS, write/erase/readback/commit faults, preservation of earlier sectors, ambiguous committed checkpoint recovery, 37-byte final sector, streaming SHA-256 and data corruption detection. The signed endpoint test uses actual AES-GCM/HMAC and 78 application messages, with explicit arm/disarm, wrong target, tamper and replay rejection. These are host tests, not physical flash power-cut or target tests. The larger Linux persistence and reference protocol regressions remain independent.

## Remaining integration gates

Before enabling live OTA: implement exclusive target ownership interoperable with ESPHome OTA and safe local admission, actual per-node credentials and durable release floor, shared live RX/TX dispatch with a real source, unified airtime ledger replacing the old ledger for ALL TX (conservative migration, no debt reset), ordinary queue priority and status retries, explicit abandon/recovery, target build and measured flash latency/RAM/watchdog impact. Validate boot image and rollback before activation. Do not expose a production enable switch yet. Compression may be implemented independently on the host, but the next runtime increment should close the above integration gates before transmitting firmware on a real node.
