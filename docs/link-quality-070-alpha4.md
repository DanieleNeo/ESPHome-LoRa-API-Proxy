# 0.7.0-alpha4 — Link Quality Intelligence

## Scope

Add descriptive quality evidence per associated peer, based on the existing authenticated five-probe operational Link Survey. This is a gateway-only algorithm; it introduces no RF packets, automatic surveys, RF commands, PHY changes, or persistent state. Passive RF aggregation remains a distinct input for a later recommendation engine. There is deliberately no synthetic quality score.

## Evidence model

`components/lora_api_gateway/link_quality.h` exposes `LinkQuality::evaluate` and a structured `LoraApiGateway::link_quality(slot, now)` accessor. The current survey is the sole source; starting a new survey replaces prior evidence. Results are not pooled across PHYs or sessions. A new authenticated association clears the survey; forgetting a peer already clears its context. Offline, running, incomplete, changed-PHY and expired observations are explicitly reported rather than mapped to zero quality. Completed evidence expires 15 minutes after the last probe. The report is recomputed at the existing one-second RF report cadence. No NVS changes.

A complete survey requires all five logical probes to have been admitted for transmission. `first/sent` and `confirmed/sent` are observed round-trip first-attempt and eventual confirmation fractions, not directional packet-delivery probabilities. Retries are additional admitted TX attempts, not the number of lost RF packets. Budget denial or interruption does not count as a failed RF sample. Actual transmission may still fail at the driver. Paired RSSI/SNR values are accepted only from first-attempt confirmations with finite values on both sides. Retried responses are not mixed with first-attempt measurements.

Two-sided 95% Wilson score interval lower endpoints are displayed for both confirmation fractions, assuming independent Bernoulli trials. Five successes out of five give a lower endpoint of about 56.6%, and four out of five give about 37.6%. RF loss may be correlated, so these are illustrative statistical bounds, not guaranteed reliability. Five probes cannot justify a 99% delivery claim. No automatic changes are authorized by this evidence.

The SX1261/2 datasheet, section 6.1.1, Table 6-1, provides typical demodulator SNR thresholds from SF6 (-5 dB) through SF12 (-20 dB), in 2.5 dB steps (https://www.alldatasheet.pl/html-pdf/1148171/SEMTECH/SX1262/13217/38/SX1262.html). We subtract the threshold for the measured SF from the **minimum observed paired SNR** in each direction; the absolute difference of mean paired SNRs indicates asymmetry. This is a descriptive SNR margin, not a calibrated link budget or a prediction for another PHY. Missing valid pairs omit margins and asymmetry. The existing survey report continues to expose mean RSSI and SNR. Changes in TX power, mobility, interference and sample selection can affect comparability even at the same PHY; the current survey does not record per-probe TX power. Do not treat its results as present conditions or use them to autonomously lower power. Re-survey after configuration changes.

## Native API

`proxy_link_quality` is a diagnostic text sensor named `LoRa link quality evidence`, discovered on each survey-capable virtual node. It reports validity, round-trip first and final confirmations, retry count, paired count, both Wilson lower endpoints, minimum directional SNR margins and mean SNR asymmetry when available. It stays below the HA text state length limit. A reserved entity-key collision is rejected. Existing `proxy_survey_report` and `proxy_rf_network` are retained. No YAML modifications are required for this feature; no frontend changes.

## Qualification

- Unit test: `tests/test_link_quality.cpp`: count validation, minima, retry exclusion, unavailable samples, PHY mismatch, offline, cancellation/budget, expiry and wrap, all SF thresholds and 5,150 Wilson (k,n) combinations.
- Both full simulated transport backends include native discovery/state assertions after a five-probe survey with one dropped receipt, and all prior end-to-end scenarios.
- Host suite timed out after alpha7; remaining C++ tests and golden comparison run separately with success; 51 unaffected reference records and three explicitly changed alpha13 layouts verified. New test passed with ASan/UBSan. Static distribution YAML check passed.
- Target ESPHome build, physical RF and real Home Assistant remain unqualified. The host lacks ESPHome. No repository push or user distribution.

## Next

Combine current evidence with passive observations and conservative local-policy-aware candidate filtering. First produce explanations/recommendations only; verify evidence sufficiency and power/PHY provenance before enabling any automatic adaptation. Do not interpret absence of observation as absence of interference.
