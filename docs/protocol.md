# Radio protocol L/1 and virtual API

## Radio packet

All integral multi-byte fields in radio protocol are little endian. Maximum physical payload 194 bytes. Header (18 bytes, authenticated but not encrypted): magic `0x4c`, version `1`, tracker STA MAC (6 bytes), NVS boot epoch (uint32), snapshot sequence (uint32, starts at 1), fragment index (uint8, starts at 0), fragment count (uint8, 1..4). Followed by ciphertext (1..160 bytes) and AES-GCM tag (16 bytes). Nonce: boot epoch (4), sequence (4), fragment index (1), last 3 bytes MAC. Unique radio key per node required. The epoch must never be rolled back for a reused key. No ACK in this first read-only version; incomplete snapshots are discarded at the next sequence. Reassembly accepts out-of-order parts within 30 seconds; duplicates rejected. Replay protection only in RAM at gateway.

## Snapshot payload

Length-prefixed strings (one-byte UTF-8 byte length): hostname (1..31), friendly name (0..63); count of numeric entities (1..16); repeated entity: object ID (1..31), name (0..63), unit (0..16), device class (0..24), accuracy decimals (0..7, uint8), IEEE 754 binary32 little endian. Nonfinite values normalized to missing. Max full serialized payload 640 bytes. Schema and values are applied together only after authenticated complete reassembly and validation. Stable key derived from FNV-1a of object ID; collisions rejected. API identity from actual tracker MAC. Registry is in RAM; reconstructed from each snapshot.

## Native API proxy

TCP 6054, separate Noise PSK, responder handshake NNpsk0 using ESPHome noise library; binary protobuf framing. Supported messages: Hello (1/2), DeviceInfo (9/10), ListEntities (11 -> 16...19), SubscribeStates (20 -> 25), Ping (7/8), Disconnect (5/6). Unsupported features are not advertised. No control commands, remote logs, OTA or service calls. Up to four virtual TCP client sessions. The physical gateway API is normal ESPHome on TCP 6053. Device offline closes only virtual sessions. Registry schema changes close virtual sessions for re-enumeration.

## 0.4.0 extension

See [bidirectional.md](bidirectional.md) for v2 control frames, compact telemetry, receipt and upgrade behavior. The v1 description above is retained for legacy compatibility.
