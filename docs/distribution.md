# Git distribution 0.3.0

> Current release: [0.6.0-alpha5](extended-catalog-060-alpha5.md).

> Upgrade the gateway first, then the nodes; preserve NVS, secrets and the operating PHY.

The repository supplies reusable external components, not mandatory firmware packages. The two root YAML examples are complete and editable; only `external_components` points to Git. `proxy.local.yaml` and `tracker.local.yaml` use the same firmware configuration with local components. Existing package files remain for users who choose to import them; they are not required and are not the canonical examples.

Use a common `secrets.yaml` with repository URL/ref plus existing keys. `refresh: always` is for development. For a qualified release pin a Git tag or immutable commit; use a longer refresh period if desired. Changes to example YAML in the repo will NOT silently change copied local device YAML: compare and adopt new settings intentionally. Changes to components are retrieved automatically at compilation. Pushing a commit does not trigger a firmware update.

Before updating a remote gateway, preserve the current OTA credentials, Wi-Fi, static IP/fallback and physical pin mapping. The old 0.1.2 YAML is sufficient for a code-only mDNS test because the new option defaults true. For migration to standalone YAML, replace the package import with the full example, not a combination of the two, to avoid duplicate OTA definitions. Do not copy the checkout's secrets into Git.

To opt into radio controls, add `lora_radio` to the gateway external component list and copy the new `lora_radio:` block from `proxy.yaml`. The old packages intentionally do not enable it.
