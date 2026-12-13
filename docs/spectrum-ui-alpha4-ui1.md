# Spectrum Analyzer UI1 (0.5.2-alpha4 frontend overlay)

This frontend-only update preserves the alpha4 firmware, radio ownership, timing,
wire protocol, entity IDs and NVS. No ESPHome rebuild is needed.

## Install in Home Assistant

Copy `frontend/lora-survey-card.js` to `/config/www/lora-spectrum-card.js`.
Register `/local/lora-spectrum-card.js?v=ui1` as a JavaScript module in Dashboard
Resources. Remove the old resource if no other dashboards use it. Reload the
browser and replace the old Spectrum and settings cards with the single
`frontend/gateway-survey-card.yaml` card. Check the actual entity IDs. The new
custom element is `custom:lora-spectrum-card`, and displays `alpha4 · UI1`.
A separate filename and element name avoid accidentally reusing a previously
registered alpha3/alpha4 custom element. The old element name remains supported
when not already registered, and the settings mapping is optional for standalone
probes. No external JavaScript or HA backend extension is necessary.

## Behavior

- Fixed DOM and CSS grid; coherent data only, batched canvas updates via
  requestAnimationFrame, responsive high-DPI canvas. Incomplete chunks leave
  the last complete frame visible. Status has a fixed single-line area and a
  full tooltip. Stable selectable RSSI scale replaces changing automatic bounds.
- Both plots share the exact same MHz domain and conventional tick divisions.
  Pointer/touch selection and keyboard arrows on a focused graph move a shared
  frequency marker. Escape clears it. Marker values refer to the latest frame.
  Waterfall contains up to 90 received frames, newest first; time labels give
  relative arrival times, not a uniformly sampled time axis. Peak color scale
  is fixed from -127.5 to -60 dBm. Display span crops already acquired data only.
- Collapsible integrated controls: profile, bandwidth, start/end (MHz in UI,
  kHz on wire), step, publication FPS, occupancy threshold and timeout. Presets
  stage acquisition bounds; Apply sends changed settings individually via HA
  services and waits for matching reported states. Intermediate device plans
  may be invalid; final plan must be aligned and <=144 bins. Apply is not an
  atomic firmware transaction: a partial failure leaves confirmed settings
  applied and the remaining edits pending. Start is blocked while edits are
  pending or the plan is invalid. No automatic start after Apply. Stop before
  changing settings. Configuration remains volatile as in alpha4.
- Latest-frame RSSI and session Max Hold continue to be decoded separately;
  native Max Hold is used only when both chunks match the same frame. Clearing
  browser history does not reset gateway session Max Hold. CSV exports the full
  latest acquired frame, not only the display zoom.

## Verification

`node tests/test_survey_card.js` tests the chunk and hold decoders.
`python tests/test_survey_card_browser.py` (optional Playwright/Chromium) tests a
real browser with simulated HA entities and service calls, 100 consecutive
frames, incomplete updates, stable control positions and identities, preservation
of edited values, range validation, confirmation of settings, Start/Stop, zoom,
shared marker and layouts at 340/620/930 px. No live HA or RF test was performed.
The existing firmware tests/results are unchanged by this frontend overlay.
