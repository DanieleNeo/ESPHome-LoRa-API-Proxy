# Multi-node registry and independent sessions — 0.5.1-rc2

> Historical release notes. The current migration and discovery behavior is documented in [RC3](unanimous-migration-051-rc3.md).

## Scope

RC2 is an intermediate release, cumulative from 0.5.1-rc1-fix1 (includes FIX2's Select-triggered migration). It supports independent enrollment and operation of up to eight nodes, not a distributed profile transaction. Multi-member frequency changes are **blocked**, even when only one member is online. This deliberate safety gate remains until unanimous PREPARE/COMMIT/VERIFY is implemented. No wire format changes and no changes to the node YAML are required.

## Registry and addressing

The full MAC selects a durable slot. An authenticated JOIN_REQUEST may reserve an uncommitted candidate; only a session-key-authenticated JOIN_CONFIRM persists a new member. A candidate expires after ten seconds. The legacy one-node admission path is only retained for the first peer when strict association is not enabled. New members require authenticated association. Legacy unassociated telemetry cannot operate alongside multiple registered peers. Each slot contains an independent candidate, session keys, snapshot watermark, fragment assembly, descriptor, response and command queues, control state and diagnostics. The physical radio, gateway boot epoch and monotonically increasing downlink sequence, airtime budget, and TX scheduler are shared. TX completion is explicitly attributed to the slot that started it, not to the most recently received packet.

Slot zero reads the original `lap_rx_guard/snapshot` NVS record without migration or erasure; slots one through seven use `snapshot1` through `snapshot7`. The stored MAC remains enrolled across restart; an enrollment-only record has sequence zero until the first accepted snapshot. An accepted snapshot updates that slot's replay watermark before state is published. Offline members remain registered. Duplicate MAC records on restore are treated as invalid durable state. Duplicate live virtual hostnames are rejected instead of sharing an identity. Use unique ESPHome and virtual node names for each physical node. No administrative removal is implemented in RC2: do not clear NVS or nonce epochs as a workaround. A full registry rejects additional enrollment instead of evicting an existing member.

Each enrolled slot has a persistent TCP port: base port + slot (default 6054–6061), with its own cached API entity registry and mDNS delegate. The physical gateway stays on 6053. All virtual API endpoints currently share the configured Noise PSK; radio peers share a network root key but have different derived session keys. Per-node credentials are future work. Up to four TCP clients per slot and sixteen total are permitted. HA can continue using the first node at 6054. Multiple mDNS delegates are implemented but not qualified on real ESP-IDF hardware.

`Registered nodes` counts durable membership, including offline nodes, while `Online nodes` counts live telemetry. `Radio association active` and `Virtual API mDNS published` indicate at least one active association or announcement, respectively. No list of devices or remote sensors is required in gateway YAML. Eight slots are a provisional resource bound, not a validated eight-node RF capacity claim.

## Shared radio scheduling

ACKs are scheduled before join offers and ordinary commands; peers are visited round-robin within each class, with at most one new TX per scheduler pass. With multiple enrolled peers a short receive guard after TX provides an opportunity for the addressed node to reply. Each peer's retry/timeout is independent. A pending fragment or ACK may delay ordinary commands. The simulator does not model real collisions, capture, or actual SX126x timing, and this is not yet a full MAC layer. The single radio has one shared durable airtime budget, not eight independent budgets.

## Discovery and migration restrictions

- `RENDEZVOUS` (default): enroll additional nodes while operating on bootstrap 868.300 MHz. If a single-node network is already on another channel, return it to bootstrap before adding a second device. RC2 deliberately does not move an existing multi-member network for a new join. A single enrolled node still uses the previous rendezvous migration and recovery code.
- `SCAN`: additional nodes can enroll directly on the gateway's current verified channel; the gateway remains there without discovery windows. Both sides must use the same discovery mode and compatible channel plans.
- With two or more registered members, selection of a different channel is rejected and the Select returns to the active channel. This applies even after a gateway reboot and with offline members. It is not an implementation of unanimous migration. Do not select another operating channel expecting a multi-node change until RC3.
- The 869.525 MHz hardware downlink failure is unresolved; RC2 includes FIX2 but makes no physical RF correction. A future distributed site survey is planned.

## Hardware qualification

Apply the cumulative patch over FIX1, commit and push. Update the gateway via OTA; the existing FIX1 node can remain installed. Keep all YAML, keys, Wi-Fi, OTA and NVS unchanged. With the existing node, test automatic Select, rollback and Ping. Before adding another RENDEZVOUS node, return to bootstrap and wait for verification. A second or third device needs its own hardware-correct YAML, unique `esphome.name` and unique `lora_api_node.node_name`; reuse the compatible network ID, mode and radio key. Test distinct MACs, ports, entities, individual power commands and independent disconnects. Check that selecting a different channel with multiple enrolled members is rejected, including when a member is offline and after reboot. Never erase persistent epochs to repeat tests.

Host qualification includes the actual gateway/node C++ over simulated radio/NVS (three independent devices in each mode, independent NVS namespaces, commands, telemetry, offline membership and restart, stable port assignments); the simulated LAN and mDNS do not perform real TCP Noise handshakes or multicast. The native firmware compile, real RF collisions, memory use at maximum registry occupancy and multiple simultaneous mDNS advertisements require hardware testing.
