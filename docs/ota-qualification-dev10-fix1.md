# 0.8.0-alpha17-dev10-fix1 — qualification follow-up

**Status: candidate; feature freeze remains in effect.** This is a regression correction and qualification run, not a feature release. No device was accessed or flashed. No runtime C++ or JS change, no radio/bundle/NVS format change and no mandatory user configuration change. Runtime version stays dev10.

## Baseline and fix

Baseline archive: `ESPHome-LoRa-API-Proxy-0.8.0-alpha17-dev10.zip`.
SHA-256: `181253cd76ae5b6ab745e8b22245f7ede963839130fe5ba74393822f0bd0c1a0`.

The unmodified baseline failed `tests/check_distribution.py`: the ordinary local proxy imported `lora_ota_controls` while the remote proxy did not. Restore the original common component list and explicitly import the optional controls only in `ota-gateway-qualification.local.yaml`. Add assertions to `test_ota_ha_controls.py` for that separation. Ordinary remote/local distribution, workflow, controls and rollback policy checks pass after the correction. ESPHome package list merge semantics are documented at https://esphome.io/components/packages/; actual codegen/merge is still a target build gate.

## Results of this run

| Group | Exit | Result | PASS markers |
|---|---:|---|---:|
| static | 1 | FAIL (before fix) | 0 |
| static-fixed | 0 | PASS | 10 |
| general | 124 | TIMEOUT | 36 |
| general-tail | 0 | PASS | 9 |
| rf-legacy | 0 | PASS | 72 |
| rf-async | 0 | PASS | 64 |
| banks | 0 | PASS | 5 |
| supervisor | 0 | PASS | 16 |
| noise-framing | 0 | PASS | 3 |
| browser | 0 | PASS | 2 |
| target-stubs | 0 | PASS | 8 |
| noise-python-install | 1 | BLOCKED | 0 |
| noise-python-real | 1 | BLOCKED | 0 |
| noise-real | 1 | BLOCKED | 0 |
| target | 2 | BLOCKED | 0 |

The general host suite was interrupted by a 110-second timeout after the traffic-schedule test completed. The remaining adaptive-network, RC1 and golden-record steps were rerun separately using the identical runner flags, limiting its source loop to `test_adaptive_network.cpp`; all passed. Thus all constituent host tests were covered across two invocations; the original single invocation did not exit zero. Both real gateway/node C++ RF simulations (legacy and native async) completed with exit zero. RF and flash are simulated; no physical qualification is implied. The Chromium suite uses simulated HA state/services. ASan/UBSan applies to the Noise framing/worker and native controls adapter. ESP32 syntax checks use synthetic API declarations only.

## Open gates and reproducible commands

- `python tests/test_ota_noise_client.py` — actual Python Noise loopback, blocked by `ModuleNotFoundError: noise`.
- `python tests/run_ota_noise_real.py` — actual C++/Python interop, same immediate missing dependency; requires the native ESPHome Noise-C fork matching the target revision and `LAP_NOISE_C_CFLAGS`, `LAP_NOISE_C_LIBS`. No independent crypto implementation or plaintext/TLS fallback.
- `python tests/run_ota_target_build.py` — compile-only, blocked because `esphome` executable is unavailable. Use the supported ESPHome release (minimum specified by YAML), native toolchain and disposable fixture credentials. Neither this command nor the fixture is for flashing.
- After both gates pass, remove inactive historical TLS fixtures and references, rerun affected tests, then qualify hardware, including bootloader rollback, flash/radio latency, watchdog and power cuts. Do not promote to alpha17/RC1 before applicable gates pass.

A pip installation attempt returned no matching distribution for `noiseprotocol` in this environment. No claim is made that the package is unavailable publicly. No target build or actual Noise handshake was executed. No automatic changes to GitHub or hardware.

Compression remains raw LZMA1, 4 KiB dictionary, independent 4 KiB sectors and delta updates. Deployment remains suspended.
