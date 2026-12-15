# Radio protocol and virtual API — 0.6.0-RC1

## Current operational profile

Use authenticated discovery (v3) and session-bound data (v4), with separate keys for v2 control traffic. Maximum physical packet 194 bytes; up to eight 160-byte fragments, 32 entities and 1280 bytes of uncompressed descriptor. Current descriptor marker `00 FE`, current delta `00 FA`, optional compression `00 FC`; sparse composite command marker `03`. See the alpha12–alpha14 sections for precise details. RC1 adds no new wire layout. Replay watermarks and airtime are durable. Strict association is the default; old non-associated data is not admitted in this profile. Historical sections below describe protocol evolution, not alternate recommended deployments. Incomplete reassembly buffers are reclaimed on timeout. A completed snapshot whose persistence fails is not published and can be retried.

**Security boundary:** the configured RF root is a shared network credential, not an individual device trust boundary. Per-session keys bind full MACs and fresh challenges; compromised root credentials permit impersonation. Do not reset NVS epochs without rotating the affected keys. Per-node credentials remain planned.

## Historical L/1 description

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

### Climate entities (0.6.0-alpha10)

Extended kind 9, 19-byte trait metadata, 14-byte state, operation 21 (42-byte actuator plaintext). Native API IDs 46/47/48. See [native Climate](native-climate-060-alpha10.md) for layouts and capability validation.

### Entity engine (0.6.0-alpha11)

No new wire format. The compile-time registry declares the existing state and trait encoding and operation IDs, and the same descriptor/full/delta codec paths consume it. The node binds readers and command callbacks to the frozen ordered catalog. See [entity engine](entity-engine-060-alpha11.md). Alpha10 golden records cover the existing legacy and extended layouts; the protocol version and authenticated frame layout are unchanged.

### Protocol optimization (0.6.0-alpha12, historical)

The historical `00 FD` delta is replaced by `00 FB` with a 1–4 byte catalog-sized bitmap. `00 FC` introduces bounded adaptive LZSS compression of associated snapshot plaintext, selected by modeled airtime and decoded after fragment authentication/reassembly. The outer RF header and security invariants are unchanged. See [alpha12 wire details](adaptive-compression-060-alpha12.md). Older delta descriptions above are historical; mixed versions are not supported as a deployment requirement.

### Generic property serialization (0.6.0-alpha13)

`00 FA` replaces `00 FB`; the catalog bitmap is unchanged but composite values have a nested property bitmap followed by changed canonical property bytes. Light uses 2 mask bytes; Cover and Climate 1. Scalar encoding and full snapshots remain unchanged. Composite Light/Climate commands use plaintext marker `03` with a sparse flag-ordered property body; ordinary commands retain marker `01`. The RF header, keys and security invariants are unchanged. Prior delta and composite-command layouts are not accepted. See [current wire details](generic-properties-060-alpha13.md).


### Additional actuators (0.6.0-alpha14)

Fan (kind 10, operation 22), Lock (11, 23), Valve (12, 24) use existing authenticated descriptor/compact/delta formats and the 28-byte control payload. Fan state is flags + LE16 speed; Lock state is a one-byte native enum; Valve state is integer percent + operation. Fan and Valve use the generic property codec; see [wire layouts and limitations](additional-actuators-060-alpha14.md). No RF header or NVS change.

## 0.7.0-alpha2 passive survey extension

Immediate operation 25 (`PassiveSurvey`, value 0) uses the existing authenticated 20-byte control payload. Optional capability byte 1 after the 46-byte extended receipt; byte 3 signals exactly 40 appended bytes of fixed-order RSSI measurements. A successful 87-byte plaintext receipt is 121 bytes on RF. Only the matching associated command accepts the report; raw receive scan takes place before LoRa restore, and a cached receipt is replayed for command retry without repeating the sweep. See [remote passive survey](remote-passive-survey-070-alpha2.md) for the centre order, interpretation and failure behaviour.

## 0.7.0-alpha3 gateway-side aggregation

No change to the alpha2 radio protocol. Successful correlated authenticated passive reports feed a volatile bounded history. A LAN-only native diagnostic text sensor publishes the aggregate; see [RF aggregation](rf-aggregation-070-alpha3.md) for its `v1` report format and freshness/coverage rules.

## 0.7.0-alpha6 temporary TX power trial

Standalone operation 26 (`PowerTrial`) uses the existing 20-byte control layout with sequence zero and signed target power in dBm. The node only accepts a reduction of 1–2 dB, in local bounds, with the opt-in flag and verified association, idle transport and no conflicting operation. The gateway proposes 2 dB reductions. Receipt byte 33 uses bits 2 (capable) and 3 (trial active); bit 3 without bit 2 is invalid. No frame growth. The 180 s lease begins at successful application, is not renewed by duplicate requests and expires locally even without downlink; rollback is performed at the next safe driver opportunity. No new NVS key or persisted reduced value. See [power trial](adaptive-power-070-alpha6.md).

### 0.7.0-alpha8 — coordinated recommendation-driven trials

No frame or NVS layout change. An opt-in gateway may select a current recommendation on explicit request and run the existing group transaction. Repeating VERIFY with a fresh authenticated command sequence and the same transaction token is already supported by the node. Two complete rounds, unchanged power and finite bidirectional SNR with a 6 dB observed margin are required before the durable decision. Missing/weak/retried evidence triggers existing pre-commit recovery. After durable commit, finalization failure is reconciled, not rolled back. See [coordinated network](coordinated-network-070-alpha8.md).

### 0.7.0-RC1 — migration consolidation

Manual and adaptive migration share a conservative wrap-safe lease reserve starting at the gateway COMMIT phase. Before a durable preference write, a complete FINALIZE phase must still fit within the earliest possible member lease. Manual migration refuses to interrupt a running link survey. A node receiving an authenticated command after its committed lease expires restarts discovery before the response cache or command dispatcher is consulted. A missing FINALIZE after the durable gateway decision does not revert that decision; peers rejoin on the selected PHY. No new wire or NVS schema.
