# Runtime FAST and individual OTA credentials — 0.8.0-alpha7b

## Scope
This is a partial operational-runtime increment, not a deployable OTA implementation. The gateway/node TX seam now admits locally opted-in FAST on the qualified 869525 kHz PHY. It keeps the original durable aggregate ledger and its NVS keys. A separate local credential catalog and individual-session KDF protect the OTA protocol from ordinary shared-root compromise, and bind to the existing live association. RX dispatch, package persistence, exclusive flash ownership, compact target LZMA SDK, and activation are not connected in production. No remote OTA control is exposed. Host-only qualification; no real RF or target build.

## Shared airtime policy
Optional `radio_policy.fast_high_band_duty_cycle_percent` defaults to 0; a nonzero value is accepted only with EU868, 869525 in the local allowlist, and a value at least the configured ordinary duty and at most 10%. Keep radio manager/gateway policies identical. The existing ERP ceiling remains unchanged. This option raises the local high-band hard ceiling for ordinary and FAST traffic, not the low-band ceiling or NORMAL OTA quota. No automatic retune. LABORATORY remains explicit with its existing temporary lease; it cannot simultaneously enable FAST. Apply only under the applicable regulatory conditions; the model is not a compliance certification.

All TX reservations still count in `lap_gw_air/airtime` or `lap_node_air/airtime` respectively; no new airtime NVS namespaces. The total recent airtime of both bands is compared with the current band's cap. This is intentionally conservative: after high-band traffic exceeds the low-band ceiling, lower-band traffic (including discovery/control) may be blocked until enough debt expires, up to approximately one rolling hour plus the existing guard. A reboot conservatively restores debt without credit for powered-off time. Disabling FAST also retains debt. Do not schedule an automatic return to bootstrap after a high-budget transfer without separate band accounting or verified remaining low-band budget. Independent per-band durable migration is still an open gate. A driver rejection retains reserved debt. The prepared TX slot now distinguishes Started (in flight) and Completed (successful driver completion), needed by the sender's logical state machine. Only one frame at a time; the request/response direction is sequential. Simultaneously offered uplink/downlink frames can overlap on the half-duplex simulated radio, so no collision-free scheduling claim is made.

Example (future opt-in only):

```yaml
radio_policy:
  profile: EU868
  duty_cycle_percent: 1
  fast_high_band_duty_cycle_percent: 10
```

## Static individual OTA roots
On gateway, optional `ota_node_credentials` list (up to 8, distinct nonzero unicast MACs and distinct 32-byte base64 roots). On node, optional `ota_radio_key` (32 bytes). Roots must differ from the ordinary shared radio root. Provision via local configuration/secrets, never send a root by radio. The C++ catalog rejects incomplete byte configuration, duplicate MACs/roots, malformed identities and shared root. Gateway chooses only the credential matching the authenticated association request MAC; node uses only its own root. Neither automatically arms OTA. Store secrets safely: provisioned roots are present in compiled firmware, and at-rest protection/revocation is still an installation concern. A leaked OTA root is not the firmware-signing key, which remains offline. All normal traffic still uses the original shared-root association mechanism.

`IndividualOtaSession` derives separate up/down keys with HMAC-SHA256, domain `LAP-OTA-IND-v1`, both MACs, epochs, and handshake sequences. `OtaSecureFrame` retains its independent OTA derivation and AES-GCM/replay guards. Binding is one-time per object, and the owner must retain the instance for the authenticated association lifetime across pauses; recreating a session on the same association would reset sequence state and is forbidden. `retire()` is permanent. Session lifecycle is not yet attached to the live packed RX/sender. The protected binding functions check the live association and the static catalog. Tests use actual OpenSSL HMAC/AES-GCM, with an independent root, including wrong key, shared-root-only adversary, replay, and a changed handshake within the same boot. No production key generated or bundled.

Future example (not a deployment instruction):

```yaml
# Gateway
lora_api_gateway:
  ota_node_credentials:
    - mac: "02:00:00:00:00:01" # illustrative, replace with actual node MAC
      key: !secret tracker_ota_root
# Node
lora_api_node:
  ota_radio_key: !secret tracker_ota_root
```

## LZMA and pending gates
Retain raw LZMA1 lc=3/lp=0/pb=2, 4 KiB dictionary and independent sectors. A renewed attempt to obtain the pinned 7-Zip SDK decoder (24.09 LzmaDec.c) failed in this environment. No SDK source vendored or ESP32 build claimed; the host reference uses liblzma. See upstream https://github.com/ip7z/7zip/blob/main/DOC/lzma.txt for the C decoder dependencies. Complete durable package storage/streaming, exclusive flash ownership, running-image identity adapter, durable release floor and live RX/send lifecycle before enabling operational OTA. Also replace aggregate-only high-band accounting with safely migrated independent budgets prior to automatic FAST profile return. Boot selection and rollback remain separate milestones.
