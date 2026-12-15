# 0.8.0-alpha17-dev7 — Noise Qualification & Operational Simplification

Development candidate derived from the exact dev6 ZIP. No deployment, no direct repository publication, no mandatory YAML or RF/bundle/NVS format changes.

## Host upload hardening

The gateway reply contract is one encrypted status byte per record (17 ciphertext bytes). The Python client now rejects any other length instead of buffering surplus authenticated plaintext for a later request. The handshake has an absolute ten-second deadline; the entire connected protocol has an absolute 600-second deadline. Socket I/O is bounded by the remaining deadline and the configured idle timeout, at most 30 seconds. Partial progress cannot reset the absolute deadline. An interrupted FINISH still has unknown publication status; inspect the gateway rather than automatically retrying.

The gateway server also drops an in-progress handshake if memory admission becomes false. This is a conservative admission check, not a measured ESP32 resource guarantee. The target still requires real SDK compilation and hardware validation. No new cryptographic implementation is introduced.

## One dedicated key

`python tools/ota_upload_key.py --out /protected/location/gateway-upload.key`

The generator uses the operating system CSPRNG, writes 32 bytes encoded in base64, does not print the secret and refuses existing paths including symlinks. The POSIX creation mode is 0600; on Windows restrict the actual ACL separately. Protect the parent directory and never commit the file. The existing uploader accepts `--key-file`; supply the same secret to the gateway through the trusted local runtime `start_local_ota_upload` API. The generator does not commission the device, embed secrets in YAML or write hardware flash. Rotation requires stopping the listener and supplying a new key. Use separate keys for native API, virtual API, radio and upload.

## Real cross-library integration gate

The new harness `tests/run_ota_noise_real.py` uses the real C++ `Esp32NoiseUploadServer` (POSIX socket APIs), a native host build of the **ESPHome fork** of Noise-C, production Python `NoiseStream`, the real serialized mailbox/session/ingress and POSIX signed bundle publication. It deliberately does not use a simulated cipher or handshake. It checks a successful upload, signed manifest refusal, incomplete upload preservation, wrong key/prologue, malformed framing, altered ciphertext, same-session and cross-session replay, and the unchanged empty job state. It uses test-only credentials and loopback. A timeout is not accepted as a successful security refusal.

In a Linux development environment, install the host requirements and build the same revision of the ESPHome Noise-C fork used by the target. Supply the actual native include/link flags (examples are placeholders, not actual installed paths):

```sh
python -m pip install -r tools/requirements-ota-upload.txt
python tests/test_ota_noise_client.py
export LAP_NOISE_C_CFLAGS='-I/path/to/actual/fork/include'
export LAP_NOISE_C_LIBS='/path/to/actual/native/library.a'
python tests/run_ota_noise_real.py --sanitize
```

Include any link dependencies required by that particular build. The classic upstream Noise-C API/revision is not assumed to be compatible with the maintained ESPHome fork. The script does not fetch arbitrary code or substitute fake cryptography. A host library result would still not qualify the FreeRTOS task, entropy, ESP-IDF linkage, flash/cache timing or radio/boot behavior on physical hardware.

References: https://noiseprotocol.org/noise_rev34.html ; https://components.espressif.com/components/esphome/noise-c ; https://api-docs.esphome.io/noise__handshake_8cpp_source ; https://pypi.org/project/noiseprotocol/0.3.1/ .

## Actual qualification status

Host key generation/permissions, strict record length, fragmented reads, absolute deadline, offline bundle preparation, C++ framing/task tests with ASan/UBSan, storage A/B and supervisor regressions, distribution configuration parity and declaration-only target/harness syntax checks executed. See the accompanying actual logs. Both real Noise tests remain blocked: Python noiseprotocol is absent, package download/install failed, and the native ESPHome Noise-C fork/toolchain is unavailable. The new interop harness has not been linked or executed against real Noise-C. The older TLS fixtures are retained for historical verification only; the active gateway has no TLS fallback. Remove them only after real Noise qualification. No Device Builder integration or physical key provisioning completed; no measured memory or latency claim. No new features should take priority over obtaining a real build/test environment.
