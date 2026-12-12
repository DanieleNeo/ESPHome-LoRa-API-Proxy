# Field investigation: 869.525 MHz

## Evidence (2026-12-12, FIX1, ESPHome 2026.11.3)

The gateway accepted full descriptors during all three 869.525 MHz trials (uplink RSSI -102, -93, -104 dBm, SNR 5.2, 11.0, 2.8 dB). All trial ACK attempts returned success locally but no Trial RX callback appeared at the node. In contrast, migrations to 868.100, 868.200, 868.400 and 868.500 MHz completed with bidirectional confirmation. The node's trial reconfiguration did not resolve the failures. Recovery and restoration of the previously verified preference worked. No RF measurement was made; successful TX status is not evidence of received RF or correct radiated power.

## External references

- Semtech SX1262 product page: https://www.semtech.com/products/wireless-rf/lora-connect/sx1262 (150–960 MHz chip range).
- Heltec Wireless Tracker: https://heltec.org/project/Wireless-Tracker/ (HF variant 863–928 MHz).
- ESPHome exact driver: https://github.com/esphome/esphome/blob/2026.11.3/esphome/components/sx126x/sx126x.cpp (configure resets, calibrates and programs RF frequency; image calibration group is shared for 868.3 and 869.525 MHz; CRC errors do not reach listeners).
- Meshtastic radio settings: https://meshtastic.org/docs/overview/radio-settings/ (EU default LongFast center 869.525 MHz). This is a plausible interferer, not evidence that any such transmitter was present.

## Suggested isolation tests

1. Record the spectrum around 868.1–869.65 MHz at both sites using an SDR or spectrum analyzer (waterfall and peak hold); compare quiet and active periods. Disable the project's transmissions during receive-only noise measurements if practical. Do not infer identity from spectral occupancy alone.
2. Repeat a short-distance link test with suitable antennas, without increasing TX power. If the fault vanishes, link margin or local interference becomes more likely. If it persists, compare RF frequency and emitted power on the two devices using appropriate test equipment.
3. If spare boards are available, test the native driver directly at a fixed 869.525 MHz from cold boot (same modulation and legal power/airtime limits, no migration); compare with a retune from 868.3 MHz. Do not change the remotely installed gateway's bootstrap frequency for this test.
4. If fixed-frequency communication works but retuning fails under equivalent RF conditions, investigate driver configuration/IRQ handling and compare with the newer driver when qualified. If both fail, inspect antennas, local interference and RF front-end.

FIX2 changes only gateway UI initiation and release metadata, not RF behavior. The channel remains optional via `allowed_operating_channels`; users can exclude it from both peers' allowlists if necessary, retaining bootstrap. Never bypass RF policy, airtime admission, or authenticated migration to test a channel. RC2 adds persistent multi-node membership but blocks multi-member migration pending unanimous commit. The RF incident is still open; see [site survey roadmap](site-survey-roadmap.md).
