# Native Noise qualification addendum — alpha17-dev10-fix4

> Historical development record. The alpha17 candidate removes the obsolete OTA TLS transport, credential partition support and certificate tooling. See `ota-qualification-080-alpha17.md` for current qualification.

## Scope and gate

The FIX4 target build and Python/Python Noise loopback were successful according to the operator's supplied logs. Native Python/Noise-C interoperability remains an independent gate. This addendum modifies test tooling only; the firmware source, configuration, radio protocol, bundle format and persistence remain byte-identical to FIX4. Historical inactive TLS is retained until the real interoperability gate passes. No release promotion or device flashing is authorized by this addendum.

## Exact dependencies

ESPHome 2026.11.3 declares Noise-C 0.1.31 and ESPHome libsodium 1.10021.12 in `esphome/components/noise/__init__.py`. Use the corresponding official Espressif registry source archives (packaged libsodium already contains its patched submodule), and the pure Python noiseprotocol 0.3.1 wheel. The Linux native CMake build links the actual fork and its sodium target; it disables the protocol name table, fallback and HFS as the ESP-IDF component does. It uses the official sodium RNG rather than the ESP32 entropy hook. OpenSSL remains a host test dependency, including for the signed bundle and historical test fixture; it is not the operational transport.

References:
- https://raw.githubusercontent.com/esphome/esphome/2026.11.3/esphome/components/noise/__init__.py
- https://components.espressif.com/components/esphome/noise-c/versions/0.1.31/readme
- https://components.espressif.com/components/esphome/libsodium/versions/1.10021.12/readme
- https://raw.githubusercontent.com/esphome-libs/noise-c/v0.1.31/CMakeLists.txt

## Collect dependencies on Windows (no WSL required)

From `C:\lap-qual`, with the existing Python virtual environment:

```powershell
& .\tests\collect_noise_dependencies.ps1
```

The output `lap-noise-dependencies.zip` contains only the two public registry archives, the pure Python wheel and SHA256 manifest. The download URLs are version-specific links from the official registry. The SHA256 manifest detects transfer corruption; it is not an independent authenticity proof. The collector refuses an existing output file and rejects invalid archive responses. It has not been executed on Windows in this environment. No project secrets, firmware or user configuration are included.

If the collector cannot download a component, retrieve its archive from the corresponding official registry page. Do not substitute unpinned sources or fake libraries.

## Execute in the Linux test environment

With GCC, CMake, OpenSSL development files, Python with cryptography and pip:

```sh
python tests/run_ota_noise_native.py --deps /path/lap-noise-dependencies.zip
python tests/run_ota_noise_native.py --deps /path/lap-noise-dependencies.zip --sanitize
```

The runner checks input names, hashes, component manifests, source layout and archive traversal. It installs the wheel into an isolated temporary directory without index access. It builds the actual C++ server from the existing gateway header and upstream Noise-C/sodium, with assertions enabled, and runs the existing signed bundle TCP loopback and rejection cases. The native server fixture initializes the Noise library and bounds the wait for startup. No credentials from production are required. No ESP32 device is accessed. A successful native test does not qualify ESP32 runtime memory, flash latency, task scheduling or physical rollback.

## Evidence available now

- Input checks and CMake configuration tests use synthetic files/targets only; they do not prove crypto or actual library compilation.
- Existing distribution checks, Noise framing/worker tests and client controls completed successfully.
- Actual dependency acquisition failed: the package index did not offer noiseprotocol in the restricted environment and GitHub DNS resolution failed.
- The collector and real native build remain to be executed against the official archives. The native source and cryptographic gate are not claimed as passed.
