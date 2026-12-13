# LoRa Site Survey — roadmap

Current implementation: alpha1 independent probe, alpha4 exclusive high-performance GFSK shared gateway monitor (legacy SX126x), and 0.5.3-alpha1 finite passive candidate PHY search. Alpha2 adds bounded, non-authenticated header evidence and four configurable external slots. See [alpha2](site-survey-053-alpha2.md) and [first Site Survey](site-survey-053-alpha1.md). See [alpha4 guide](fast-monitor-052-alpha4.md) for what is implemented and remaining qualification.

The site survey is optional and should be reusable independently of the API proxy. It must not bypass the radio scheduler, local regulatory policy, airtime accounting or authenticated migration.

- **0.5.2**: passive frequency sweep using a supported radio backend, instantaneous RSSI / peak / noise percentile / sampled occupancy, repeat sweeps and waterfall, optional independent Wi-Fi probe. Distinguish channel occupancy estimates from calibrated SDR measurements. RSSI sweep cannot observe the entire band simultaneously; resolution is limited by the actual receiver bandwidth, settling time and sampling.
- **0.5.3**: passive network survey, known PHY profiles and public frame/header recognition for LoRa API Proxy, Meshtastic and MeshCore. CAD or energy alone is not protocol identification. Report confidence and unknown LoRa rather than invent a network identity. No mesh membership, private payload decryption, secret collection or automatic transmission. Optional public advertisements of our own gateway require a separate, airtime-accounted opt-in and must never carry credentials.
- **0.7.x**: coordinated distributed surveys at gateway and client sites, bounded results and safe restoration of the operating profile, optional recommendation across all members. Changing the network profile still requires unanimous transaction consent; no automatic unilateral migration.

Radio ownership must be exclusive. The native SX126x driver in the current baseline has no public instantaneous RSSI or CAD API. Evaluate a supported extension, separate backend or dedicated second radio. Never issue independent or concurrent SPI commands to a managed radio. Alpha2 uses a gateway-granted exclusive lease and the existing native SPI client; IRQ routing is masked and the cached operational radio settings are restored before releasing the lease. A shared-radio survey necessarily interrupts or defers reception; make that explicit and use coordinated measurement windows. A dedicated radio avoids retuning the operational transceiver but still requires RF isolation. Survey data can use an optional Lovelace card; do not generate hundreds of individual frequency entities. Provide CSV/JSON export, actual sample times and configuration metadata. Remote transfer must be bounded and subject to airtime limits.

The 869.525 MHz investigation is an initial use case: nominal hardware frequency support is not proof of adequate link margin. Compare measurements at both endpoints and use SDR or fixed-frequency qualification when available. See `rf-investigation-869525.md`. No RF cause has been confirmed.

## Monitor ownership (alpha3 decision)

Operational and Monitor are mutually exclusive on a shared radio. Spectrum Monitor repeats passive RSSI sweeps until explicit Stop or a safety timeout. The planned protocol-aware Site Survey runs a finite passive search and restores Operational automatically, including on cancellation/error/timeout. No gateway transmission or airtime reservation occurs while Monitor owns the radio. Coordinated remote-node silence requires a separate authenticated pre-monitor transaction, with bounded leases and explicit failure handling; its radio messages must be accounted for before entering Monitor. Do not silently freeze or bypass remote airtime budgets.

## RF-BENCH 1 feasibility gate

Before alpha4, measure the existing shared radio with normal/fast loop, RC/XOSC, BUSY timing and GFSK receive-only sweeps. See [RF-BENCH](rf-bench-052.md). Choose a backend and production acquisition plan only after examining field results.

RF-BENCH1 field acquisition passed the initial speed gate. Alpha4 adopts that path; defer a complete driver replacement until backend portability or additional capabilities justify it.
