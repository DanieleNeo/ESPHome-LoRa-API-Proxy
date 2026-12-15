# 0.8.0-alpha17-dev9 — Operational Controls & Consolidation

Development candidate from the exact dev8 archive. Native ESPHome entity adapter, source-level target integration and selected host regressions only. No target build, real Noise interoperability, or physical qualification. No mandatory YAML, RF, bundle or NVS format changes. Deployment suspended.

## Optional native gateway controls

`lora_ota_controls` registers a native Select, thirteen Buttons and six diagnostic Text Sensors on the **physical gateway's encrypted ESPHome API**, not the virtual node APIs. No new LAN protocol, firmware transfer path or radio operation. Existing configurations need no controls. Add `lora_ota_controls` to the external component allowlist if using one. A linked `ota_deployment` with an explicitly embedded dedicated upload key is required for these controls; the existing trusted local runtime-only provisioning path remains available separately. `!secret` does not encrypt the firmware image at rest. The optional controls do not commission missing storage, reset the latency tripwire, change flash partitions, provision credentials or perform node-local authorization. Those remain independent trusted local steps.

```yaml
# Fragment only; NOT a complete deployment configuration.
lora_ota_controls:
  gateway_id: virtual_gateway
  local_consent: !lambda |-
    return false;  # safe qualification fixture; replace only after qualification
  upload_lease_ms: 600000
  fast_lease_ms: 3600000
  targets:
    - board: esp32-s3-devkitc-1
      target: !secret ota_target_mac
      public_key: !secret ota_manifest_public_key_hex
      minimum_release: 1
      inactive_capacity: 1572864
```

First target must exactly match the gateway's initial deployment policy. Up to eight distinct MACs, each with a separate enrolled OTA radio credential and locally configured board, public key, version floor and capacity. These are trusted policies, not values supplied by the HA client. The select uses MAC labels, not volatile slot IDs. Runtime start/activation/reconcile resolves the selected MAC to a current route and the existing owner still validates association and manifest identity. A failed selection does not publish a new selected option. The diagnostic selected-target MAC is authoritative if other trusted C++ code changes the policy. No target is automatically selected from an incoming bundle. A recovered pending/staged job requires the compatible signed policy; FAST recovery must first return safely where required.

Native API encryption and the configured upload PSK are independent. Treat every client with the native API key as an operator capable of pressing the buttons. The required local consent lambda is an independent, maintained, trusted local authorization input (e.g. physical service input); do not implement it as a remotely writable HA switch or an always-true lambda. Health/admission checks remain mandatory. No grant on boot. The qualification config leaves both health and consent false. The gateway checks consent/health on each granting operation and while a control-issued grant/job is active; a loss closes upload, pauses radio transfer, releases health/query ownership and requests coordinated FAST return. No automatic regrant/resume. Close upload, pause, and return FAST are available even after consent loss. Revocation is cooperative; it cannot undo a transmission, flash commit or reboot already performed. If the gateway loop stalls, the network worker's existing heartbeat/lease mechanism remains relevant.

## Workflow and button semantics

1. Explicit local commissioning and node receive authorization are prerequisites. Select the configured target; open the bounded Noise upload window. Use the existing `ota_prepare_upload.py` to prepare/sign/upload the application image. Close upload; wait until the listener task and mailbox have drained. A stored byte count is not proof of installation or current policy compatibility.
2. Prepare NORMAL or FAST (full). Optional Prepare delta NORMAL/FAST uses the last durably confirmed job for the same MAC and board as a historical base hint. If unavailable, the request is refused; use full. The bundle selector uses full if it contains no matching delta; if a matching delta is selected, the node independently checks the exact actual base size/hash. A stale historical base can fail; cancel the pending job and prepare full, rather than silently accepting a different image. Only the single durable job record is kept, not a per-node catalogue of base images.
3. For FAST, explicitly enter FAST with bounded lease (default 1 hour; configurable up to the existing coordinator limit). Wait for Ready before Start/resume. The existing unanimous migration and airtime policy remain in force. Start/resume does not implicitly grant node receive permission or migrate. Pause preserves the durable job and resume requires new explicit action. Return FAST is coordinated; no forced retune. Cancel is explicit durable cancellation, not undo of a prior install.
4. STAGED means the image was received and verified, not installed. Return to normal route before activation. Activate is an explicit separate request and still requires the node's local authorization and boot-health conditions. Do not equate accepted button with reboot success. After re-association and boot-health window, use Reconcile to query installed identity. Only authenticated matching installed proof and successful journal persistence reach CONFIRMED. No inferred success from elapsed time or 100% transfer. The query is bounded by the existing installed client. No automatic activation, boot confirmation, resume or reconcile after restart.

Diagnostics: job state includes durable job MAC/release, FAST state, selected target, progress in committed image bytes (unknown pending/resume; staged/confirmed indicate verified bytes, not necessarily running firmware), upload state and stored bundle bytes, last action accepted/refused. Activation/health and reconcile windows are distinguished from staged idle. Publish changed states only, at most periodic 1 Hz plus explicit interactions. Buttons are requests, never optimistic final-success states. This increment adds native entities only, not a bespoke Lovelace card or Device Builder Install integration.

## Qualification and limitations

- Exact UI adapter with fake gateway and ESPHome declaration stubs; tests startup has no command, index bounds, selection failure, explicit dispatch/lease values, honest staged state. ASan/UBSan for this adapter; not an actual native HA API connection.
- Static schema policy and qualification fixture tests; native API encryption, target uniqueness/credentials, initial policy, PSK and false consent. Python source syntax and actual gateway C++ translation unit host syntax with declaration stubs. Real ESPHome codegen/build remains required.
- Real signed bundle and simulated supervisor/FAST, explicit local operation revocation preserving durable staged journal, confirmed historical base for exact MAC/board, authenticated installed proof and storage regression (344 injected flash faults); host only. Noise framing/worker lifecycle regressions are simulated; no real cryptographic Noise interoperability.
- No new storage worker. Prepare and some flash operations still run synchronously in the ESPHome loop, so measure latency including HA actions under RF traffic. The tripwire is not preemption. No target memory, watchdog, safe bootloader, physical rollback or RF guarantees. Full general, transport simulator and browser card regressions were not rerun. Actual HA transport/permissions and consent wiring need qualification. Do not install the fixture.
