# Radio protocol L/1 and virtual API

## Radio packet

All integral multi-byte fields in radio protocol are little endian. Maximum physical payload 194 bytes. Header (18 bytes, authenticated but not encrypted): magic `0x4c`, version `1`, tracker STA MAC (6 bytes), NVS boot epoch (uint32), snapshot sequence (uint32, starts at 1), fragment index (uint8, starts at 0), fragment count (uint8, 1..4). Followed by ciphertext (1..160 bytes) and AES-GCM tag (16 bytes). Nonce: boot epoch (4), sequence (4), fragment index (1), last 3 bytes MAC. Unique radio key per node required. The epoch must never be rolled back for a reused key. No ACK in this first read-only version; incomplete snapshots are discarded at the next sequence. Reassembly accepts out-of-order parts within 30 seconds; duplicates rejected. Replay protection only in RAM at gateway.

## Snapshot payload

Length-prefixed strings (one-byte UTF-8 byte length): hostname (1..31), friendly name (0..63); count of numeric entities (1..16); repeated entity: object ID (1..31), name (0..63), unit (0..16), device class (0..24), accuracy decimals (0..7, uint8), IEEE 754 binary32 little endian. Nonfinite values normalized to missing. Max full serialized payload 640 bytes. Schema and values are applied together only after authenticated complete reassembly and validation. Stable key derived from FNV-1a of object ID; collisions rejected. API identity from actual tracker MAC. Registry is in RAM; reconstructed from each snapshot.

## Native API proxy

TCP 6054, separate Noise PSK, responder handshake NNpsk0 using ESPHome noise library; binary protobuf framing. Supported messages: Hello (1/2), DeviceInfo (9/10), ListEntities (11 -> 16...19), SubscribeStates (20 -> 25), Ping (7/8), Disconnect (5/6). Unsupported features are not advertised. No control commands, remote logs, OTA or service calls. Up to four virtual TCP client sessions. The physical gateway API is normal ESPHome on TCP 6053. Device offline closes only virtual sessions. Registry schema changes close virtual sessions for re-enumeration.

## 0.4.0 extension

See [bidirectional.md](bidirectional.md) for v2 control frames, compact telemetry, receipt and upgrade behavior. The v1 description above is retained for legacy compatibility.

## 0.4.1 extension

The v2 header and key derivation remain unchanged. Control plaintext type 1 is 20 bytes (target MAC, target node boot epoch, snapshot sequence, operation and signed value). Snapshot sequence zero means a standalone command; operation zero (ACK only) is invalid in that case. Operation 4 is Ping, with value zero. Power wire bounds are -3..22 dBm; the local installation policy, not the wire format, sets the effective upper limit.

Receipt type 2 retains the 29-byte legacy form. The 33-byte extended form appends four bytes: capability extension marker `2`, signed effective TX cap, unsigned configured hardware ceiling, policy code (0 EU868, 1 LICENSED, 2 LABORATORY). The receipt correlates the gateway MAC, gateway boot epoch and gateway frame sequence; the receipt's own header binds the node MAC, boot epoch and receipt sequence. Retries reuse identical authenticated ciphertext. Legacy receipts do not advertise immediate command capability. The new gateway decodes both formats; the old gateway does not understand the extended receipt.

See [immediate-commands.md](immediate-commands.md) for scheduling, session boundaries, capability validation, uncertainty handling, and remaining limitations.

## 0.4.2 transport hardening

No wire-format change from 0.4.1. See [transport consolidation](transport-042.md) for completion-based timing, durable airtime and snapshot watermark, and the recovery rules.

## 0.5.0 discovery and association

Header versions 3 (discovery) and 4 (session-bound telemetry) reuse the 18-byte header. Associated control frames keep version 2 but use independent session keys. See [radio-discovery-050.md](radio-discovery-050.md) for wire layout, key derivation, admission and recovery. The legacy v1/v2 path remains available only when allowed by gateway configuration.

## 0.5.1-rc2 multi-node extension

No wire format change. The gateway routes by full MAC and uses independent session, replay and reassembly state. A single shared gateway epoch/sequence and physical airtime budget are retained. The stable virtual API ports default to 6054–6061, with four sessions per peer and sixteen total. See [RC2 architecture](multi-node-051-rc2.md). The earlier single-node API description above is historical.


## 0.5.1-rc3 transaction extension

The v2 frame layout is unchanged. Standalone control operations 6–9 represent ChannelPrepare, ChannelCommit, ChannelVerify, and ChannelFinalize. Their signed 32-bit value is a positive transaction token: bits 4–30 encode the nonzero per-gateway-boot transaction number, bits 0–3 the index in the fixed operating-channel table. Bit 31 must be clear. Session keys, MAC, epoch and receipt sequence bind the individual operations. Nodes accept COMMIT, VERIFY and FINALIZE only with the matching token and local phase; PREPARE and COMMIT independently validate channel policy. Old nodes reject unknown operations, so no migration fallback is attempted. Discovery v3 adds an optional offer-only extension: marker 2 followed by little-endian uint32 operating kHz. Marker 1 (SCAN) is unchanged and mutually exclusive with marker 2. See [RC3](unanimous-migration-051-rc3.md).

## 0.5.1-rc4 shared PHY extension

Operations 10–13 carry a canonical authenticated PHY token and use the same unanimous phases as RC3. A packed PHY decision is saved atomically in the existing NVS preferred key; the authenticated JOIN_OFFER extension 3 announces it to rendezvous clients. Fixed-modulation operations and discovery formats are retained. The rolling-hour ledger uses the physically tuned PHY, including during rendezvous windows. See [RC4 exact encoding, timing and restrictions](phy-migration-051-rc4.md).

## 0.5.1-rc5 finite SCAN extension

The authenticated v3 join body retains its byte layout and marker 1 for SCAN. In SCAN mode its existing frequency, bandwidth, SF, CR and preamble fields now describe the entire physically tuned catalog PHY, not only a fixed-modulation channel. Request, Offer and Confirm must match that PHY exactly. RENDEZVOUS frames and the existing offer-only handoff extensions are unchanged. PREPARE and COMMIT check local catalog membership in addition to the local channel mask. No change to operation token encoding, data frames, epoch or NVS record layout. Update all participants before a non-default SCAN PHY migration; old SCAN clients cannot discover a non-default modulation. See [RC5](network-manager-051-rc5.md).

## RC6 authenticated restart hint

Discovery v3 adds kind 4 (Restart). It uses the existing discovery envelope and gateway-specific downlink discovery key, the new durable gateway epoch and a fresh control sequence. Target MAC and challenge epoch/sequence are zero. The PHY description follows the existing mode rules (bootstrap for RENDEZVOUS, current catalog PHY with SCAN extension for SCAN); no handoff extension is accepted. A live node accepts only a newer epoch from its associated gateway MAC and matching network/mode/profile, then starts the normal authenticated discovery exchange. No state is installed from the hint. Legacy receivers ignore the new kind. No changes to other frame formats. See [RC6](network-manager-051-rc6.md).

### 0.5.2-alpha1 receipt extension

The optional authenticated 46-byte receipt includes airtime capability/state and measured debt, effective budget and estimated control wait. Operation 14 accepts 0/1 for the explicitly opted-in laboratory override. See [encoding and compatibility](airtime-and-survey-052-alpha1.md). Existing 29/33-byte receipts remain accepted by the updated gateway. Update gateway before nodes.


## 0.6.0-alpha2 extension

Alpha2 typed snapshots and extended PHY tokens preserve legacy numeric frames and canonical legacy PHY codes. See [typed entities and laboratory channel plan](typed-entities-060-alpha2.md) for the new encoding, local admission rules and rollout requirements.

## Alpha3 extension

See [authorized actuators and extended PHY](actuator-entities-060-alpha3.md) for the new typed descriptors, catalog-bound standalone commands and wide PHY tokens. The existing formats remain supported.


## Alpha4 and alpha5 extensions

Alpha4 adds change-triggered snapshots without a new wire encoding. Alpha5 adds the `00 FE` extended descriptor (see [extended catalog](extended-catalog-060-alpha5.md)), preserves the old `00 FF` typed and numeric codecs and raises the data-frame fragment count to eight. Control and discovery remain single-fragment. The GCM header, key derivation, nonce, authentication, compact update layout and NVS records are unchanged. The gateway must be upgraded before sending extended descriptors.

## Alpha6 delta extension

`00 FD` (authenticated associated data only) encodes the catalog fingerprint, previous acknowledged state sequence, 32-bit field bitmap and typed values in index order. See [delta format and recovery](delta-state-060-alpha6.md). Full descriptor and compact all-values encoding remain unchanged. The gateway checks exact baseline before state mutation and retains the reconstructed complete state.

## Alpha8 Light extension

See [native Light](native-light-060-alpha8.md) for kind 7, 12-byte typed state, mode traits, and operation 19 (74-byte standalone plaintext). Older catalogs and operations retain their original format.

## Alpha9 Cover extension

Kind 8, one-byte capability mask, three-byte typed state, operation 20 using the existing 28-byte actuator plaintext. See [native Cover](native-cover-060-alpha9.md) for precise layout and availability/STOP semantics. Previous kinds and operations retain wire layouts.
