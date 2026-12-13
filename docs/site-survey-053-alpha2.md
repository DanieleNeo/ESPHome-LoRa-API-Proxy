# 0.5.3-alpha2 — Passive protocol header evidence

## Scope

Alpha1 and UI2 have field-demonstrated reception of candidate PHY activity. Alpha2 adds structural header checks to the existing five-slot, two-pass, receive-only Site Survey. It does not authenticate Meshtastic/MeshCore/Proxy packets, join a mesh, decode messages, export node IDs, use keys, send advertisements, or change the operational transport. The spectrum monitor, tracker wire protocol, credentials, airtime accounting and NVS format remain unchanged.

## Evidence model

For each candidate profile the `RX` count still represents RX_DONE events without a reported header/CRC error. IRQ flags are latched; polling can merge or miss events. A header match means that the bytes satisfy the selected family's documented structural constraints, NOT that the packet belongs to a verified network or even that the protocol is uniquely identified. No confidence percentages or device counts are inferred.

| Expected family | Check |
|---|---|
| Proxy | 18-byte v1–v4 wire header, magic, nonzero epoch/sequence, fragment index/count, permitted frame length. GCM authentication is deliberately not attempted. |
| Meshtastic | 16-byte header, nonzero destination/source/packet ID, non-broadcast source, nonzero HopStart and HopLimit <= HopStart. This conservative policy may miss older/zero-HopStart frames. Arbitrary traffic can pass these tests. |
| MeshCore | v1 header, supported payload type, optional transport-code offset, encoded path length/hash size and bounds of the remaining frame. No path, transport code or payload interpretation. This is a weak structural discriminator. |
| Generic | No buffer reads or protocol inference. RX events remain unclassified. |

`matched + other + unread = RX` for each published alpha2 result. `other` includes generic RX and headers that did not satisfy the expected family, not a count of a different identified protocol. `unread` means the header could not safely be checked, e.g. a changed RX buffer descriptor or a command failure. If a hardware read fails, stop and restore as for other SPI errors. A matching descriptor before and after the read does not prove that the buffer was unchanged in continuous RX. Read only the bounded candidate prefix (18 or 16 bytes, or two individual MeshCore header bytes). On an unrelated frame this prefix can include non-header bytes; none is interpreted as message content, saved or published. No payload decryption. Keep raw header bytes local to the function.

SX126x `GetRxBufferStatus` (0x13) and `ReadBuffer` (0x1e) are read-only and admitted only while the existing gateway survey lease is owned. ReadBuffer wraps explicitly at the end of the 256-byte buffer. The existing TX opcode allowlist, masked DIO1, restore retry, timeout and operational interlocks remain. Survey still generates no gateway LoRa TX. Other nodes may continue to transmit; their own airtime budgets are unaffected by the monitor.

## Extensible catalog (bounded slots)

By default, the same profiles as alpha1 are used: live Proxy PHY, three Meshtastic candidates, MeshCore Narrow. The first slot is always the operational Proxy profile. The other four can now be replaced by an ordered `site_profiles` list in the existing `lora_gateway_survey` block. See `site-profiles.example.yaml` for a merge-only example. This release intentionally keeps exactly four external slots to preserve the five existing result entities and ten-visit progress. It does not yet support an arbitrary-size catalog or runtime catalog editing.

- Names: unique, 1–36 ASCII characters, letters/digits/spaces/underscore/dot/hyphen, not `Proxy PHY`.
- Center frequency: 863000–870000 kHz. Receive-only; this is not a TX channel policy.
- Bandwidth (quoted string): `31_25`, `62_5`, `125`, `250`, `500` kHz; SF7–12, CR denominator 5–8, preamble 8–64, 16-bit nonzero/non-FFFF sync word, family Generic/Proxy/Meshtastic/MeshCore.
- Standard IQ and explicit header remain fixed. Other configurations, e.g. implicit header or different IQ, are not yet searched. Presets are candidates; actual devices can change PHY and protocol version. Alternate PHYs have not been RF-qualified.
- Two visits per profile, 15 seconds per visit by default. `site_dwell_seconds: 5..60` controls observation; total timeout remains ten visits plus 30 seconds. Catalog settings require a gateway rebuild.

## Frontend and migration

Rebuild only the gateway using the current ESPHome 2026.11.3 legacy SX126x backend. Keep Wi-Fi/API/OTA secrets, NVS, tracker firmware and the existing Lovelace YAML (including the five `site.results`). No required ESPHome YAML change for the default catalog. New frontend path: `frontend/lora-spectrum-card.js` (delete the former `frontend/lora-survey-card.js` from the repository). Copy to `/config/www/lora-spectrum-card.js` and set resource `/local/lora-spectrum-card.js?v=053a2`. Card type stays `custom:lora-spectrum-card`. The UI also accepts old alpha1 reports, which do not include header evidence. Version label `0.5.3 · A2`.

The card retains UI2 scan animation, stable rows and progress, and shows header-match counts, unclassified events and unread counts. Slot IDs in new reports/progress permit custom names while maintaining the entity mapping. A profile match must not be interpreted as a network name, authenticated device or cause of interference.

## Qualification

Host C++ classifier tests cover length, fragmentation, hop and path constraints. Transport simulation exercises header reads including buffer wrap, default/custom profiles, Generic without buffer reads, mismatch/unread counters, zero TX, restore, stop and timeout. Node and Chromium tests cover old/new reports, slot validation, custom names, counters, animation and existing spectrum controls. See `tests/host-results.txt` for actual runs. Full ESPHome target build, real RX buffer command behavior, protocol classification on known transmitters, false positives and long-duration RF qualification are still pending. No direct comparison with known Meshtastic or MeshCore transmitters was possible here.

## References

- Local proxy wire header: `components/lora_api_wire/wire.h`.
- Meshtastic mesh algorithm / clear header: https://meshtastic.org/docs/overview/mesh-algo/
- Meshtastic radio settings: https://meshtastic.org/docs/overview/radio-settings/
- MeshCore packet format (v1): https://github.com/meshcore-dev/MeshCore/blob/main/docs/packet_format.md
- SX126x command definitions: https://github.com/Lora-net/sx126x_driver/blob/master/src/sx126x.c
