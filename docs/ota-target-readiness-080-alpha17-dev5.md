# 0.8.0-alpha17-dev5 — Secure Provisioning & Target Readiness (partial)

> Historical development record. The alpha17 candidate removes the obsolete OTA TLS transport, credential partition support and certificate tooling. See `ota-qualification-080-alpha17.md` for current qualification.

Baseline: exact alpha17-dev4 ZIP. Host qualification only. Deployment suspended.

## Optional protected credential input

`start_local_ota_upload_protected(expected, lease_ms)` is a trusted local C++ API, never a network command. It reads a `LAPTLS01` DER container from the dedicated `lap_tls_keys` data partition (subtype 0x41) only if the partition is encrypted and flash encryption is actually enabled. The caller must independently supply the expected SHA-256 of the exact container. A missing or mismatched digest, read failure, malformed envelope, unencrypted partition or disabled flash encryption refuses startup. The bounded temporary allocation is wiped on destruction; the TLS task retains its existing synchronous-copy and wipe behavior. No credentials printed, no automatic listener or grant at boot. The existing RAM input seam remains available. The partition is read-only to this API; no write, erase, eFuse changes, or automatic credential provisioning. Provisioning/rotation and trusted boot policy still require a separately qualified local commissioning process. Flash encryption alone does not ensure code integrity or protect against an already compromised running firmware; secure boot/debug policy matter. Do not enable irreversible device security settings just to try this feature. A read/hash/parse operation remains synchronous; measure latency before operational use.

## Target layout preflight

`tools/ota_target_preflight.py` checks a resolved partition CSV against declared physical flash capacity and maximum application image size. Requires two OTA app slots, otadata and NVS; gateway additionally requires two independently sized bundle banks (data subtype 0x40); optional protected TLS checks `lap_tls_keys` capacity >= 24622 bytes and encrypted flag. The checker rejects overlapping or unresolved entries, alignment failures, duplicate labels and capacity errors. This is not a full ESP-IDF partition validator, does not verify firmware build, bootloader rollback, actual flash encryption or partition-table offset, and never writes to the device. Assumes default partition-table location 0x8000. Example (illustrative, not a deployment command):

```sh
python tools/ota_target_preflight.py --partitions resolved.csv --role gateway --flash 8M --image 2M --bundle 1M
```

Add `--protected-tls` only if evaluating the optional encrypted credential partition. Check actual ESPHome-generated partition table and actual image sizes; do not infer flash capacity from board name. The 1 MiB bundle value is an example, not a project default. Full+delta bundles can exceed application size. A physical firmware build and rollback validation remain mandatory.

## Transport decision

TLS protects PC-to-gateway confidentiality, endpoint authentication and transport integrity, independently of signed firmware and AES-GCM radio protection. The gateway already implements ESPHome native API Noise sessions; investigate a separately authenticated Noise upload channel using vetted existing primitives and independent per-gateway keys before investing further in PKI provisioning. Do not reuse the native API key or radio keys without an explicit threat-model review. A signed bundle alone does not authenticate upload clients or prevent resource exhaustion, tampering with unsigned transport metadata, or LAN disclosure. No transport change in this increment, no new custom cryptography, no unauthenticated fallback. Preserve bounded mailbox, authorization, publish semantics, FAST and radio protocol regardless of transport choice.

## Qualification

Host tests include real DER generation, OpenSSL digest checks, every-byte corruption and truncation, read failures, changed header, wrong/missing expected digest, callback refusal and unprotected storage rejection; ASan/UBSan. Static preflight tests, gateway/node synthetic declaration checks, lifecycle and YAML distribution checks. No target SDK, physical flash encryption, actual credential write/rotation, actual TLS task, or flash/radio latency qualification. No full general/RF simulator rerun. No mandatory YAML, radio or bundle format change. LZMA1 raw, 4 KiB dictionary and independent sectors, delta unchanged.
