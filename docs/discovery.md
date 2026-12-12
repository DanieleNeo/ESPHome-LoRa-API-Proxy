# Virtual mDNS discovery — qualification

The native ESPHome mDNS component owns the responder; the proxy does not start a second responder or modify the physical service. The proxy uses delegated hostnames and `mdns_service_add_for_host()` from Espressif mDNS 1.15.0 (used by ESPHome 2026.11.2) with `CONFIG_MDNS_MULTIPLE_INSTANCE`. It polls every 5 s, creates only an online authenticated node's announcement, and withdraws its delegated hostname when offline, disconnected from Wi-Fi or when the identity/address changes. It retries failures; manual API remains available. The only supported address is the gateway station IPv4. No secret is included in TXT. No OTA service for the virtual node is advertised. The single-node registry still binds the first authenticated MAC until gateway restart. Do not run a Wi-Fi ESPHome firmware with the same tracker identity on the same LAN.

## Test on the LAN

- Keep the existing HA tracker entry. Confirm gateway native API and OTA, and the tracker virtual API, still work after OTA.
- Check the gateway log for `LoRa API Proxy 0.4.0` and `Announced loratracker866.local:6054 MAC=...` after an accepted snapshot. An mDNS error is logged separately and does not mark the gateway failed.
- On a Linux host with Avahi, `avahi-browse -rt _esphomelib` (or `dns-sd -B _esphomelib._tcp local` and `dns-sd -L loratracker866 _esphomelib._tcp local` on a host with Bonjour). Check that physical and virtual services have different names, MACs and ports, but the same gateway IP. `avahi-resolve-host-name -4 loratracker866.local` checks the A record.
- In HA, an unconfigured device should appear under discovered ESPHome devices. Already configured MACs are deduplicated; don't remove your working entry unless you deliberately want to repeat onboarding. For a clean discovery test use a separate HA test instance or temporarily remove/re-add the tracker integration only if acceptable (entity history/automation references may be affected). Native mDNS must be enabled and UDP 5353 multicast must reach HA. Across VLANs a suitable reflector may be needed.
- Stop tracker transmissions: after 420 s the virtual API is disconnected and the service is withdrawn (check another 5 s and allow resolver cache TTL). Restart tracker and verify announcement and reconnect. If gateway IP changes, its delegated record is replaced. Do not deliberately change the IP or Wi-Fi of a remote gateway without physical recovery access.

## Scope and known limits

The host test verifies lifecycle logic using a fake backend, not real multicast behavior. Exact IDF library APIs were checked against Espressif mDNS 1.15.0; the new adapter is not compiled against ESP-IDF in this environment. If the registration fails, the manual port remains the fallback. No persistent discovery record, radio scanning, join handshake, bidirectional commands or OTA via LoRa in this release.
