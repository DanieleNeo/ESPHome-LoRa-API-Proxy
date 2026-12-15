# OTA over LoRa — 0.8.0 design entry criteria (not implemented)

The existing link supports authenticated bounded 160-byte fragments, 18-byte RF header and 16-byte tag, a 1280-byte descriptor limit, durable airtime budgeting and a half-duplex radio. An image is not an entity snapshot; do not raise descriptor bounds to firmware size. Use a separate bounded stream protocol with local control traffic priority and no automatic adaptation during an update. No OTA code or flash writes in 0.7.0-RC1.

## Data-only airtime sizing

Reproduce `g++ -std=c++17 -O2 tools/ota_airtime_estimate.cpp -o /tmp/lap-ota-estimate && /tmp/lap-ota-estimate`. For an illustrative 1 MiB image (not an actual compiled tracker image), using all 160 payload bytes for image data and the existing header/tag, 6554 frames are needed. BW125, CR4/5, preamble 8. The model includes its 10 ms margin per frame.

| SF | Full frame | Data TX airtime | Long-run 1% equivalent |
|---|---:|---:|---:|
| 7 | 318 ms | 0.579 h | 57.891 h |
| 8 | 554 ms | 1.009 h | 100.854 h |
| 9 | 995 ms | 1.811 h | 181.137 h |
| 10 | 1774 ms | 3.230 h | 322.953 h |

These are optimistic data-only costs. Manifest/chunk metadata, receipts, retransmissions, flash time, ongoing traffic and other constraints increase cost; compression can reduce transferred bytes but must be evaluated using actual images. The 1% column is a long-run budgeting equivalence, not a measured wall-clock duration, guaranteed lower bound for a single bursty rolling-window transfer, or legal authorization. Actual locally configured budgets and regulatory constraints govern every frame, including control; do not use laboratory overrides for routine OTA. Firmware size and flash partition layout must be measured on the target.

## Proposed stages and acceptance gates

1. Define a signed canonical manifest (device/board target, build ID, version/anti-rollback policy, image length, SHA-256, chunk layout, signature algorithm and key ID); verify against provisioned public key before allowing a transfer. Signing private keys remain off nodes and gateways. A shared network AES key is not a firmware signature. Review individual RF credentials and provisioning/revocation, including unicast restart hints, before production OTA. Do not silently downgrade authentication.
2. Implement bounded chunks with stable update ID and offset, bounded window and selective acknowledgement, durable checkpoint at safe flash boundaries, replay-safe session epochs, deduplication and restart/resume. Host-test using a simulated inactive partition with injected read/write/commit failures and interruption. Start with one target at a time; ordinary control, ACK and telemetry keep priority. Throttle by available airtime without bypassing the durable ledger. Define explicit abort and pause.
3. Implement an ESP-IDF-backed inactive-partition writer only after validating the partition table, board layout, bootloader rollback configuration and free RAM. Never overwrite the running partition. Verify complete image length, digest and signature before selecting boot candidate. Reboot only after explicit authorization and adequate power. Confirm successful boot only after application health checks; keep a rollback path if boot fails. Persist transfer metadata without excessive NVS wear.
4. Evaluate real firmware compression (streamable bounded-memory codecs) and later binary delta only against authenticated exact base-image identity. Do not assume a compression ratio. Prefer partial resume and selective retransmission before FEC or large windows; measure time, energy, heap and flash wear.
5. Qualify target build, power interruptions at every transition, interrupted transfer, corrupted image, wrong board/signature, low battery, rollback, restored association and long-running application tests on noncritical hardware. No production enablement before physical qualification.

Open design questions: per-node root credential isolation and rotation, bootloader/partition layout, image ingress and signing workflow, OTA channel/PHY admission, control-traffic reserve and actual compiled firmware sizes. An OTA transfer may be impractical at slow PHY and restrictive duty budgets; Wi-Fi/local serial remains preferable where available.

## Alpha1 follow-up: OTA maintenance budget

A dedicated OTA scheduler may raise its soft cap up to the locally permitted hard cap, never bypass durable accounting. Investigate separate 869.4–869.65 MHz subband accounting and a qualified 10% profile; preserve bootstrap debt and the control reserve. Existing 30-minute laboratory override is not enabled automatically and is limited to shielded/conducted or specifically authorized testing. See [manifest foundation](secure-manifest-080-alpha1.md).
