# 0.8.0-alpha17-dev6 — Noise Transport & TLS Simplification (candidate)

Baseline: exact alpha17-dev5 ZIP. Development increment only. Distribution suspended. Real Noise-C/Python interoperability and ESPHome/ESP-IDF compilation are NOT qualified. No radio, bundle, journal or NVS format change.

## Transport architecture

The optional gateway OTA deployment now instantiates `Esp32NoiseUploadTask`, not `Esp32TlsUploadTask`. There is no transport negotiation, TLS fallback or plaintext mode in this path. Use the already linked Noise-C library rather than reimplementing crypto. Pattern: `Noise_NNpsk0_25519_ChaChaPoly_SHA256`, fixed prologue `LAP-OTA-UPLOAD-v1` (ASCII, no terminating NUL). The worker uses Noise-C directly rather than the ESPHome responder wrapper because recent ESPHome wrappers may share spare ephemeral state and main-loop timing helpers. The native virtual API remains untouched. Validate thread safety, SDK integration, cryptographic entropy and actual linking before enabling the candidate on hardware.

Dedicated, independently generated 32-byte random PSK, unique per gateway and purpose. The local C++ API is now `start_local_ota_upload(const std::array<uint8_t,32> &psk, uint32_t lease_ms)`. The old certificate, blob and protected TLS startup methods are no longer part of the gateway API. Refuse all-zero keys and keys equal to the virtual API key, shared radio root or any configured individual radio OTA root. The operator must also avoid reuse of the physical native API PSK and all external keys; equality to secrets owned by other components is not tested. No YAML key embedding, automatic provisioning, flash writes for the upload PSK, or new mandatory YAML. Caller supplies the secret via trusted local runtime code; keep it private and rotate by stopping the service and supplying a different PSK. Secure persistent PSK commissioning is not implemented. The worker wipes its temporary and owned key buffers when no longer needed; Python cannot guarantee complete secret erasure. PSK authentication identifies possession of the shared gateway-specific secret, not a certificate subject or a distinct client identity. Do not expose the port to the internet.

The 10-minute maximum local grant, 5-second heartbeat, 10-second handshake timeout, 30-second upload idle timeout, one active client, bounded mailbox and no automatic listener at restart are retained. The health callback must still attest valid network/entropy readiness and local policy; an accurate wall clock is not required by Noise. Existing 16 KiB task stack and 64 KiB example heap admission are conservative initial values, not measured savings. The latency guard and bank pre-erase behavior are unchanged. Do not claim real-time radio continuity or reduced heap until measured.

## Wire contract

Each outer record is `01 || uint16_be(length) || payload`. Each of the two empty-payload Noise handshake messages is exactly 48 bytes (32-byte ephemeral public key, 16-byte authentication tag). There is no native API hello/status prefix in this dedicated upload protocol. Following the handshake, transport records are 1–512 plaintext bytes plus the 16-byte AEAD tag. Reject wrong marker, zero, oversized or noncanonical length, partial/failed connection, authentication failure, or expired lease. Each response is encrypted once and retained across partial socket sends. The worker passes decrypted bytes only to the existing mailbox; the main owner independently checks authorization and policy on dispatch. The first NNpsk0 flight may be replayed to elicit a handshake response, but cannot authorize a valid application request under the fresh session keys; rate limiting and resource admission remain necessary. No replay cache claim. No automatic retry of an ambiguous FINISH.

The inner upload request, operation codes and response status remain unchanged. The encrypted channel carries only signed package upload, not start, activation or firmware confirmation. The gateway autonomously handles radio jobs after separate authorization. LZMA1 raw, dictionary 4 KiB, independent sectors 4 KiB, delta and AES-GCM radio protection remain unchanged.

## Host usage (illustrative, not a deployment instruction)

`tools/ota_upload.py` now uses `noiseprotocol` (the dependency also used by aioesphomeapi) and prompts for the upload PSK unless a protected key file or `LAP_OTA_UPLOAD_KEY` environment variable is supplied. Install host dependencies in the intended environment using `tools/requirements-ota-upload.txt`; no key on command line. The key must be a base64 encoding of 32 independently random bytes. The runtime listener still requires explicit local authorization.

```sh
python tools/ota_upload.py --host 192.168.1.100 --port 8443 --bundle tracker.lapbundle
```

`tools/ota_prepare_upload.py` combines preparation and upload from the already compiled *application* image (not a factory/merged flash image). Operator selects exact target MAC, manifest board, monotonically increasing release, trusted P-256 signing key and optional exact installed base. Build ID defaults to a new UUID. It creates a temporary signed full/delta bundle, uploads it and cleans up the temporary directory; `--prepare-only` writes a bundle exclusively without opening a socket. It does not choose a release, obtain signing material from the gateway, compile YAML, activate or confirm anything. A lost final reply means publication is unknown; inspect state before retrying. Do not use a factory image; the offline wrapper does not fully validate ESP32 image structure. Node staging/boot checks remain mandatory.

```sh
python tools/ota_prepare_upload.py --image firmware.ota.bin \
  --board esp32-s3-devkitc-1 --target 02:00:00:00:00:01 --release 42 \
  --signing-key signing.pem --base previous.ota.bin --host 192.168.1.100
```

Addresses, keys, board and releases are illustrative. Omit `--base` if the exact installed image is unknown; use full update. The upload host can be the ESPHome Device Builder runtime, a CLI/container, CI or PC. After publication it need not remain online.

## Device Builder feasibility

ESPHome already supports Noise for native OTA and native API. However its documented CLI selects `esphome` or `web_server` OTA protocols. Reusing the cryptographic library is not the same as implementing the native OTA wire protocol: raw application upload, immediate install/ACK expectations, signed bundle, explicit activation, and LoRa transfer duration differ. No external custom OTA uploader hook was confirmed in the documented CLI. Do not spoof native OTA success or patch/fork Device Builder merely to get a button. Start with the one-command wrapper; investigate a supported integration/extension after the candidate is qualified. A future Device Builder or HA control should expose upload publication separately from asynchronous radio job progress and final confirmed state.

References consulted: ESPHome CLI https://esphome.io/guides/cli/ ; native OTA https://esphome.io/components/ota/esphome/ ; ESPHome 2026.11.2 Noise responder implementation https://api-docs.esphome.io/noise__handshake_8cpp_source ; Noise specification https://noiseprotocol.org/noise_rev34.html ; Python API https://github.com/plizonczyk/noiseprotocol .

## Qualification and legacy reference

Host record tests, threaded task lifecycle and mailbox tests, signed bundle preparation, storage/FAST/supervisor regressions, YAML/preflight and C++ declaration-stub checks were executed. Real Python Noise client test was blocked by the missing `noiseprotocol` dependency; install/download attempt failed. No actual Noise-C library, ESPHome/ESP-IDF or ESP32 hardware available for cryptographic interoperability and memory measurements. The candidate must not be deployed. Real Python-to-Python loopback test included; it is not a substitute for testing the actual target Noise-C peer. Before removing the historical TLS sources and tools, run cross-library interop, wrong key/prologue, malformed/tampered/cross-session replayed records, partial I/O, expiry/revocation/close, signed package publication and concurrent native API/ordinary radio traffic, target compile and hardware. No claim that all full suite/browser/RF regressions were rerun. Old TLS sources and tools remain for historical host qualification only, no live TLS fallback. Historical dev1–dev5 TLS-specific hardware items are superseded by these Noise checks; shared storage, boot, latency and radio gates remain.
