# Future: OTA over LoRa

Not implemented in 0.4.2. The tracker remains USB-updatable; the physical gateway continues to use its original Wi-Fi OTA.

A future authenticated firmware-transfer protocol should stage a firmware image (not a full flash/bootloader image) and manifest, with target identity, firmware version, size, hash and signature. The receiver writes bounded, indexed chunks to an inactive ESP-IDF OTA partition, checkpoints safe progress, and returns selective acknowledgments. No boot-partition change occurs until the complete signed image has been validated. Verify battery level, partition size and supported hardware before erasing an inactive slot. Preserve the active image; configure and qualify bootloader rollback and radio reconnection confirmation before remote activation. If the platform cannot roll back automatically, require another recovery mechanism before enabling remote activation.

Budget airtime in the actual permitted subband, including overhead, ACKs and other network traffic. Do not monopolize the radio for control messages. Support resume and abort, signed manifests and anti-replay; per-node authentication is required. Compression and differential updates can reduce the transfer volume but are not assumed. Gateway storage may be external or host-backed; do not require a complete image in ESP32 RAM.

Initially expose a dedicated PC/host upload utility and gateway transfer status. A virtual native ESPHome OTA endpoint could be explored later; distinguish successful ingress from successful radio delivery and remote activation, and test uploader timeout/metadata semantics. No claim of native OTA compatibility yet.
