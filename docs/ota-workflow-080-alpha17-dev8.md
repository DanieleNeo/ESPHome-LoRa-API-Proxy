# 0.8.0-alpha17-dev8 — Operational Workflow & Target Integration

Candidate derived from the exact dev7 archive. Deployment suspended; no real target build, no real Noise interoperability or physical qualification. No mandatory YAML, RF, bundle or NVS format changes. No extra OTA features.

## Optional key provisioning

A gateway may now explicitly set `ota_deployment.embedded_upload_key` to a dedicated nonzero 32-byte Base64 key, normally resolved through `!secret`. The schema validates the key against the native encrypted API (when configured), the virtual API, shared radio root and individual OTA roots. It rejects reuse without printing secrets. The existing runtime-only input remains available and is the default when this field is absent. The local runtime API also rejects a zero or reused virtual/radio key as before; callers supplying runtime keys must independently ensure separation from the native API key.

```yaml
# Fragment only; not a deployable complete configuration.
lora_api_gateway:
  ota_deployment:
    # Existing board, target, public key, floor, capacity, IP, port and health settings.
    embedded_upload_key: !secret lora_ota_upload_key
```

Generate once with `python tools/ota_upload_key.py --out gateway-upload.key`. Put the same key into protected `secrets.yaml` and the uploader's protected key file. `!secret` is source-level separation, NOT hardware protected storage: the resolved bytes are compiled into the firmware and retained in RAM. Protect source/build artifacts, backup and access to the device; rotate by rebuilding the gateway or choose runtime-only provisioning instead. This increment neither enables flash encryption nor changes eFuses. The signing private key remains on the trusted builder and must not be embedded in the gateway or node. The example configuration does not automatically commission the storage, open the listener, start a job or authorize activation.

Trusted, serialized local application code can explicitly call `id(virtual_gateway).start_configured_ota_upload(600000)` after commissioning and health/admission checks. `stop_local_ota_upload()` revokes the grant. The existing `start_local_ota_upload(psk, lease_ms)` API remains for trusted runtime key injection. A configured key is not itself a grant. No Home Assistant entity or remote API action is added in dev8; wire only to a trusted local trigger after qualification. Do not call from startup, a periodic timer or an untrusted callback.

## Operational workflow (candidate)

1. Initial local commissioning: independently identify physical flash sizes, correct partition layout, bootloader rollback configuration and trusted node identity. Install via trusted local path only after qualification. Provision journals once via existing local APIs; do not treat missing state as an instruction to reinitialize. Independently validate a real health probe. The supplied qualification files deliberately have `health_check: return false;`.
2. Use ESPHome Device Builder or CLI to compile the node application image. Select the app-only `firmware.ota.bin`, never the factory/merged flash image. Keep the release counter explicit and monotonic; keep the exact last confirmed image for optional delta generation. The command below uses the already compiled image; no separate firmware preparation commands are needed.
3. Authorize a bounded gateway upload window locally, then use:

```sh
python tools/ota_prepare_upload.py --image /path/to/firmware.ota.bin \
  --board esp32-s3-devkitc-1 --target 02:00:00:00:00:01 --release 42 \
  --signing-key /protected/signing.pem --host 192.0.2.10 \
  --key-file /protected/gateway-upload.key
```

The addresses, MAC and release are examples. `--base /path/to/last-confirmed.ota.bin` is optional and must match the installed base identity. `--prepare-only /path/to/file.lapbundle` instead of `--host` produces a bundle offline. The builder is the machine/container running ESPHome, not a new dedicated PC. The upload acknowledgement means a signed bundle was accepted/published, **not** that the node was updated. If FINISH is interrupted, inspect the gateway; do not automatically retry activation.

4. Separately authorize the radio job, node receive/activation permission and (if used) FAST lease. Existing local owner handles transmission, durable resume, staged confirmation, explicit activation, boot-health and reconciliation. The builder does not need to remain connected after publication. This increment does not expose these existing local calls to Home Assistant, and does not claim integration into Device Builder's Install button. The true remote workflow still needs a qualified trusted operational authorization interface and real hardware tests.

## Build-only target configurations

- `ota-gateway-qualification.local.yaml` extends `proxy.local.yaml`, enables gateway target composition and uses example 8 MiB flash layout (`docs/ota-partitions-gateway-8m.csv`). Two 0x240000-byte app slots and two 0x180000-byte bundle banks. Actual size of the complete full+delta bundle must fit one bank, and actual gateway app must fit each app slot.
- `ota-node-qualification.local.yaml` extends `tracker.local.yaml`, enables device composition and requests application-controlled rollback (old/new SDK option spellings). Example 4 MiB layout (`docs/ota-partitions-node-4m.csv`) with two 0x1e0000-byte app slots. Neither capacity reflects measurements of the user's hardware.
- Both use disposable secrets, uncommissioned storage, false health and documentation-only addresses. **Never flash these qualification configurations.** They do not update a physical partition table. The examples are deliberately isolated from the ordinary distribution YAML. The actual generated SDK configuration is checked by the new C++ static assertion; the runtime uses the same predicate. It refuses auto-confirmation on startup, missing rollback, and hardware anti-rollback/eFuse policy. The guard cannot prove the installed physical bootloader matches the application.

Run from the checkout in a properly provisioned development environment:

```sh
python tests/run_ota_target_build.py --config-only
python tests/run_ota_target_build.py
```

The runner copies the checkout subset to a temporary directory, creates disposable random keys and valid P-256 public key, invokes `esphome version`, `esphome config` and `esphome compile` for both roles, and propagates failures. It does not invoke `run`, `upload`, `logs` or any device access. It can fetch build dependencies through ESPHome's normal toolchain; no real credentials are used. Build outputs are temporary. Static partition checks are independent of ESPHome; compare real build outputs/partition table and hardware before deployment. `--config-only` is not a compilation. The environment used for dev8 has neither ESPHome nor noiseprotocol; the actual compile/real-interop gates remain blocked. No custom cryptography fallback or TLS fallback.

References: https://esphome.io/components/esp32/#partitions ; https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/kconfig.html ; https://noiseprotocol.org/noise_rev34.html .

## Qualification boundary

New tests exercise distinct/nonzero PSKs, disposable fixture credentials, example policies and static partition layout; eight old/new IDF macro combinations use the actual shared C++ predicate against declarations. Re-run selected host regressions and declaration-stub syntax checks; see actual log. This is not SDK compilation, physical flash/RF timing, or cryptographic Noise interoperability. Keep historical TLS sources only until actual Noise qualification, never as an active alternative. No further feature increments should substitute for the missing real build/interop gates.
