# 0.8.0-alpha1 — Secure Firmware Manifest

## Scope
Host-qualified foundation only. The firmware does not yet receive a manifest, accept radio OTA chunks, erase/write flash, or select a boot partition. The transport, RF limits, YAML and NVS schema are unchanged. The ESP-IDF mbedTLS adapter is supplied but has not been target compiled or called by the running firmware. The shared network AES root is not the signing key.

## Canonical encoding
192 bytes: 128-byte signed body and fixed 64-byte ECDSA P-256 signature (r and s, each unsigned big-endian 32 bytes). ECDSA with SHA-256 covers every body byte. Integers in the body are little-endian. No untrusted algorithm or certificate negotiation. The signer is a pinned uncompressed SEC1 P-256 public key (65 bytes); the ID is the first 16 bytes of SHA-256 of that point. The ID is only a selector/check, never a trust anchor.

| Offset | Bytes | Field |
|---:|---:|---|
|0|8|ASCII LAPOTA01 (format/domain)|
|8|32|lowercase board ID, 1–31 ASCII [a-z0-9_-], zero padded|
|40|6|exact individual target MAC, nonzero unicast|
|46|16|signer key ID|
|62|8|monotonic release counter, nonzero|
|70|4|full application image length, nonzero|
|74|32|SHA-256 of exact application image bytes|
|106|16|nonzero build UUID bytes|
|122|2|initial logical chunk size 128|
|124|4|reserved, zero|
|128|64|P-256 signature|

The manifest is larger than one 160-byte RF fragment; future transport must use bounded authenticated reassembly. It is not a descriptor or a complete firmware image. Future resume identity should be SHA-256 of the canonical signed body, **not** of the signature bytes (ECDSA signatures can have alternative valid encodings). The full image digest must be checked before activation. A signed manifest alone does not establish that the received image is intact.

`authorize` is opt-in and requires trusted local board ID, target MAC, pinned key, minimum installed release and actual inactive capacity. The output is assigned only after successful cryptographic verification. A durable, fail-closed release floor is not yet implemented; same-release resume must later be authorized by exact stored manifest identity, not by weakening the installed-release check. Do not equate application version checks with hardware secure boot or eFuse anti-rollback. Protect the running firmware and key provisioning against local replacement as appropriate. Individual RF credentials, revocation, key rotation and rollback health checks remain open before production OTA.

## Offline signing
Requires Python `cryptography`; generate a P-256 key offline (for example `openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -aes-256-cbc -out signer.pem`). Keep the private key offline, encrypted and backed up; do not deploy it to node or gateway. Sign only the application image, not a merged full-flash binary.

```sh
python tools/ota_manifest.py --image firmware.bin --board esp32-s3-devkitc-1 --target 02:00:00:00:00:01 --release 42 --build-id 12345678-1234-4234-8234-123456789abc --key signer.pem --out manifest.lap --public-out signer.pub
```

This produces a manifest and a public key file (raw point); it does not provision either. The tool refuses overwrite. Never trust a public key supplied alongside a remote manifest without independent provisioning. Use a distinct authorized release counter for each new target build; do not sign arbitrary unreviewed binaries. No real signing keys are distributed.

## OTA airtime design decision
The existing DurableAirtimeBudget has a volatile, explicit LABORATORY-only 30-minute override, and accounts for frames even during override. This is not a regulatory exemption. Do not automatically enable it on OTA start or reset durable debt. Keep normal and OTA scheduling ceilings separate from the hard legal RF policy. An OTA maintenance lease may use more of the allowed budget while retaining control/ACK/telemetry reserve and a single update target, without starving other nodes. A 100% internal lab cap is only for shielded/conducted or otherwise specifically authorized tests; it does not imply 100% practical utilization.

EU 2025/105 and Italian PNRF note 110B/related SRD rules: nominal 868.0–868.6 MHz and 869.4–869.65 MHz may have different access conditions; verify actual local regulatory requirements, occupied bandwidth and ERP. A 10% duty-cycle profile may be feasible at 869.525 MHz if all conditions are met. Current EU868 policy is deliberately shared/conservative (1%); per-subband durable accounting, candidate admission, bootstrap accounting and restoration are future changes. Changing frequency does not reset airtime debt. LBT/AFA alternatives require a compliant implementation, not merely LoRa CAD.

At 1 MiB, previous RC1 data-only model (160 data bytes per RF frame) gives SF7 34.7 min TX airtime, SF9 108.7 min. At 10% the equivalent long-run values are 5.79 h and 18.11 h. Actual alpha2+ protocol uses metadata and initially 128-byte chunks, so costs will be higher unless compression/delta or other framing optimizations reduce bytes. Half-duplex, ACK, retries and ordinary traffic further affect duration. No new airtime override is implemented in alpha1.

## Reproduction
`python tests/run_ota_manifest.py` and `python tests/run_ota_manifest.py --sanitize` generate ephemeral test keys, sign using the CLI and check the same canonical codec with real OpenSSL verification. No target crypto performance or boot verification is claimed. Next: resumable bounded block transfer and fault-injected checkpoint tests; admission and the radio budget must remain independent.
