# Typed sensors and laboratory channel plan — 0.6.0-alpha2

## Scope and rollout

This candidate extends automatic discovery to native ESPHome numeric sensors, binary sensors and text sensors. It also extends the explicitly selected LABORATORY channel plan. The native SX126x driver, survey frontend, virtual device identity, existing credentials and bootstrap configuration are unchanged.

1. Keep the existing operating PHY and NVS during the update. Update the gateway first, then every registered node. Do not select an extended frequency before every member is upgraded. Numeric-only alpha1 nodes remain compatible on legacy profiles during the rollout; older gateways cannot consume a typed catalog.
2. Automatic mode is selected by omitting the `sensors` mapping. Manual mappings remain numeric-only. No required YAML change for existing automatic nodes.
3. Keep the original API ports, Wi-Fi, OTA secrets, radio keys and the native bootstrap configuration (868.300 MHz, SF7, BW125, CR4/5, preamble 8). Do not erase NVS.
4. Check the `ENTITY_CATALOG` and `ENTITY_EXPORT` logs, virtual HA entity list and telemetry, then test profile migration if required. The existing card needs no update.

## Entity registry and API mapping

The node enumerates the native registries during late setup, with conditional compilation for the entity types available in the ESPHome build. Object IDs are stable and globally unique in the exported catalog; keys retain the existing hash. Internal and disabled-by-default entities are excluded; unsupported subdevices are skipped. The existing `exclude_sensors` option selects numeric source IDs; `exclude_entities` selects stable object IDs of any of the three types. Explicit exclusion is only supported in automatic mode. `nmea_fix_guard` applies to numeric GNSS data only.

The gateway publishes genuine numeric, binary and text entities through the virtual ESPHome API; binary and text states do not masquerade as numeric sensors. Numeric metadata remains unchanged; binary and text carry names, object IDs and device classes where available. Other metadata (icons, categories, state classes), actuators and event-driven publishing are deferred. State values are the filtered native state at the scheduled snapshot, not an instantaneous event stream. Short binary transitions between snapshots may be missed.

The limits are 16 entities in total and 640 bytes in the authenticated reassembled snapshot, subject also to the framing marker. Text is UTF-8, at most 64 bytes, not 64 characters. Empty text is valid; absent, malformed or oversized text is unavailable, not truncated. The node validates the catalog and reserves maximum text capacity before TX, rejecting catalogs that cannot fit. Exclude unneeded entities or use shorter metadata in that case. No silent partial export.

### Wire compatibility

Numeric-only full and compact formats are unchanged. Typed full snapshots begin with marker bytes `00 FF`; the typed descriptor encodes the entity kind and metadata along with its state. Compact snapshots retain `00 00`, schema fingerprint and count, followed by values in catalog order. The fingerprint includes the entity kind for typed catalogs. Numeric values are IEEE-754 binary32; binary values are 0, 1 or 2 (missing); text uses a byte length 0–64 followed by UTF-8 bytes, or 255 for missing. Decoder validation rejects inconsistent, truncated or malformed data. Existing authenticated fragmentation, replay protection, receipts and airtime enforcement apply to both formats. There is no separate runtime feature-negotiation handshake for typed catalogs: gateway-first rollout is required.

Native API message IDs: binary list/state 12/21, numeric 16/25, text 18/27. Missing state is carried using the native missing-state flag. See the [ESPHome API definitions](https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/api/api.proto).

## LABORATORY frequency plan

LABORATORY is an explicit local RF policy, not a regulatory authorization. Use extended frequencies only in a suitable conducted/shielded environment or where the operation is authorized. Nominal bandwidth containment is a software guard, not a certification of occupied bandwidth, spectral mask, ERP or legal operation. The EU868 and LICENSED legacy channel plans, power settings, airtime caps and volatile laboratory override safeguards are unchanged.

| Modulation bandwidth | Lowest centre | Highest centre | 25 kHz grid centres |
|---|---:|---:|---:|
| 125 kHz | 863.075 MHz | 869.925 MHz | 275 |
| 250 kHz | 863.150 MHz | 869.850 MHz | 269 |

Centres are strictly inside the nominal bandwidth edges. SF7–9, CR4/5–4/8 and preamble 8–32 remain the qualified software range. Other modulation settings are not added by this release. The operating-channel Select lists the 275 possible centres; Apply rejects a combination whose selected bandwidth crosses the guard. 863.000 and 870.000 MHz remain survey edges, not TX channel centres. 869.525 MHz with BW250 becomes selectable in LABORATORY, not EU868.

When `profile: LABORATORY` is explicitly selected, omitting `allowed_operating_channels` gives the full grid. A supplied list still restricts the plan, must contain 868300, and must be unique and on the grid. For example `[868300, 865000, 869525]`. Preserve the other local policy settings. On the gateway both radio manager and gateway must share identical policy (the YAML anchor already does this in the reference example). Every registered node must admit the proposed PHY for migration to succeed. Use the normal staged Select/Apply controls.

RENDEZVOUS is recommended for the full laboratory grid. The bootstrap remains unchanged and carries an authenticated operating PHY hint. SCAN has up to 1094 valid combinations with the four default scan presets, making cold discovery potentially very slow. Use a short explicit allowlist in SCAN mode. The full extended PHY wire format is canonical and independent of the local allowlist; decoding alone never grants admission. Extended PHY codes use bit 18 as a marker and an 18-bit mixed-radix index. Extended migration tokens use bit 30 as marker with a 12-bit transaction ID and the index. Legacy encodings are preserved for legacy-valid profiles. Extended transaction ID exhaustion requires restart; it does not wrap silently. The committed PHY is persisted using the existing NVS mechanism, with local validation on restore. To downgrade return to a legacy-valid PHY before installing older firmware.

## Qualification

Host tests cover typed encoding/decoding, missing and empty text, UTF-8, truncation, native API messages and stale state handling. Both simulated transport backends cover typed automatic discovery, exclusion, compact updates, an invalid text state, denial of a disallowed laboratory channel, unanimous migration and persisted-profile recovery after gateway restart. The codec test exhaustively round-trips the 163,200 valid laboratory PHY combinations and their representative migration tokens. Legacy numeric discovery, airtime and survey regressions remain exercised. These are host simulations, not ESPHome target builds, measured emissions, HA integration or RF qualification. The new native target and physical channel plan require field verification.
