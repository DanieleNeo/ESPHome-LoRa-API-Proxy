# 0.5.0 — Authenticated radio discovery

## Scope

The new radio network discovery is separate from the gateway's LAN mDNS.
A node no longer assumes it is attached just because it has a radio key; it
first discovers and authenticates a gateway, then establishes fresh session keys.
The gateway does not need a configured node name, address or list of entities.
However, the implementation still has one virtual endpoint and one persistent
node-MAC replay binding. A different node cannot replace this binding automatically.

The shared rendezvous/operating PHY remains 868.3 MHz, SF7, BW125, CR4/5,
preamble 8, explicit header, CRC and sync 0x1424. The offer describes the
frequency, bandwidth, SF, CR and preamble; the node checks these against the
supported bootstrap profile. Both endpoints still need the same native SX126x
hardware/bootstrap configuration. No retuning, multichannel scan or profile
migration takes place. These are prerequisites of the next phase; its duty
accounting must also become profile/subband aware. Regional RF policies and
hardware limits remain local and cannot be overridden by a received offer.

## Upgrade

1. Keep the 0.4.2 Git baseline and local YAML/NVS; do not erase flash or rotate keys
   independently. Upload 0.5.0 to the gateway first, then the node.
2. With no YAML change, `radio_discovery` defaults true on both ends and
   `network_id` defaults `home`. Both must have the same network ID and existing
   `radio_key`. For the gateway, `require_association` defaults false, allowing
   legacy 0.4.x data and controls until the node is upgraded.
3. The new node does NOT downgrade on timeout. A discovery-enabled node requires
   a discovery-enabled gateway. Once an association is active in RAM, the gateway
   does not accept legacy telemetry until restarted. To explicitly use the old
   mode for rollback, set `radio_discovery: false` on the node and ensure the
   gateway is not strict and has been restarted. A version rollback can require
   a newer node boot epoch because the snapshot watermark is preserved.
4. After confirming the association, optionally set `require_association: true`
   on the gateway (requires a radio ID and enabled discovery) and reinstall it.
   This rejects all legacy data, including after a gateway reboot.
5. The supplied full YAMLs contain an optional template binary sensor
   `Radio association active`. It means the gateway has an active session and
   a live associated snapshot, not merely that a request arrived. No new virtual
   tracker entities are required; the 18 existing IDs and API port are preserved.

Example options inside the existing component blocks:

```yaml
lora_api_gateway:
  # Keep all other required existing settings.
  radio_discovery: true
  network_id: home
  require_association: false
lora_api_node:
  # This is on the other device, not in the gateway YAML.
  radio_discovery: true
  network_id: home
```

## Handshake and state machine

```mermaid
sequenceDiagram
    participant N as Node
    participant G as Gateway
    N->>G: JOIN_REQUEST (node MAC, boot, fresh sequence)
    G->>N: JOIN_OFFER (gateway MAC, boot, fresh sequence; echoes request)
    Note over N,G: Derive keys from both challenges and network ID
    N->>G: JOIN_CONFIRM (session uplink key; echoes offer)
    N->>G: Full descriptor v4 (session data key)
    G->>N: Snapshot ACK v2 (session downlink key)
    N->>G: Receipt v2 (session uplink key)
```

The node waits up to five seconds for an offer after transmitting a request.
If unanswered, it starts a new request after a roughly fifteen-second backoff
plus deterministic jitter. The gateway holds one candidate for ten seconds;
a pending offer is scheduled outside the RX callback. The node accepts only an
authenticated offer for its current request and exact network ID. It confirms
with the new session uplink key, then sends a fresh full descriptor about 500 ms
after TX completion. The first authenticated snapshot ACK verifies the join on
the node. If the descriptor ACK is lost repeatedly, the existing retry machine
retries and finally discards the session and discovers again. A gateway reboot
loses active session keys intentionally, causing this same recovery. Session
keys are not persisted; boot epochs and the airtime/replay stores remain durable.

After association, immediate commands continue independently of telemetry.
ACKs, discovery and commands share the existing TX scheduler and durable airtime
budget. The radio remains half duplex. Discovery retries do not bypass RF policy.
A full descriptor may include missing GNSS/battery values on early startup.

## Wire format and key domains

Header and GCM nonce layout are unchanged. Discovery frames are version 3,
single fragment; payload: one-byte message type (1 request, 2 offer, 3 confirm),
one-byte length and 1–31 network ID bytes, target MAC (6), target boot (4),
target sequence (4), frequency Hz (4), bandwidth Hz (4), SF (1), CR denominator
(1), preamble (1). Request target fields are zero. Offer references the exact
request header; confirmation references the exact offer header. Integers are
little endian. Frame header is GCM AAD. Discovery direction keys use HMAC-SHA256
of the root key over `LAP-join` + direction byte (0 up, 1 down) + sender MAC.

Session derivation: HMAC-SHA256 of the root key over ASCII `LAP-session`, one
role byte (1 data, 2 control uplink, 3 control downlink), length-prefixed network
ID, request MAC/boot/sequence and offer MAC/boot/sequence in that order. The
confirmation uses the session uplink key, v4 telemetry uses the session data
key, and v2 control/receipt frames use the two session control keys. Existing
control payload layout and snapshot sequence semantics are unchanged. Every
fresh frame uses its own nonwrapping sequence; retries preserve sealed content.
The candidate is not the active session until confirmation is authenticated.
The durable watermark prevents older snapshots and a different previously
unbound MAC from replacing a registered node. Candidate creation does not change
the persistent replay binding. A replayed request can solicit a bounded offer,
but old confirmation ciphertext cannot authenticate against the fresh challenge.

This is pre-shared-network-key authentication, not an individual-device PKI.
Anyone with the shared key can impersonate a network participant. Use unique
keys across networks, preserve the epoch NVS, and rotate the radio key if NVS is
erased. Multiple same-key gateways are not qualified; the first valid offer is
selected, without a ranking or persistent preferred-gateway policy. RF jamming
and deliberate traffic by an authorized participant are not eliminated.

## Hardware qualification

- Gateway with old 0.4.2 node: legacy telemetry and existing controls continue.
- Update the node. Expect `Searching LoRa network home on bootstrap channel`,
  `Authenticated gateway offer`, `Join confirmation sent`, then
  `LoRa network home associated; first snapshot ACK verified` on the node.
  Gateway: `Authenticated join request`, `LoRa association confirmed`,
  `Discovered ...` (if schema changed), `Accepted snapshot` and receipt log.
- Check the optional gateway association diagnostic, virtual tracker states,
  mDNS/API, ping and immediate power change. Check physical TX value separately
  if RF measurements are needed.
- Restart the node without erasing NVS. Expect a new session and normal states.
- Restart the gateway while the tracker remains powered. After the next snapshot
  and bounded ACK retries, expect rediscovery and a full descriptor. Do not expect
  instant recovery during the normal telemetry idle period. Time also depends
  on channel and airtime budget.
- Optional: enable strict association after upgrading both endpoints. Try a
  mismatched network ID on a locally accessible test node; no association should
  appear. Restore the original network ID.

Host tests cover successful association, invalid network/key, malformed or
incompatible profile, tampered packets, lost offer/confirm, strict admission,
commands after association, gateway restart, stale offer/command/confirmation
rejection and both simulated TX APIs. Host simulation does not establish RF
reliability, native ESPHome compilation, NVS durability on real hardware, or
real driver timing. The 0.4.2 on-device success is user-reported; 0.5.0 is a new
hardware candidate. See `tests/host-results.txt` for executed results.
