# `awesome-os-github-runner` — Stream-Linked Zero-Checkout CI + Remote HIL Display

Built directly on [`distributions/rolling-base/`](../rolling-base/README.md), `awesome-os-github-runner` replaces the `~250 MB` .NET `actions/runner` + multi-GB `actions/checkout` with:

- **Zero-Checkout `.awesome-oci/` CAS Streaming:** Hydrates jobs directly from content-addressed SHA-256/512 blobs.
- **`lo` In-RAM Dynamic Linking (`b8g-lo-abi.h`):** Links `b8g-display-win32.dll`, `whp-linux.dll`, and `vk-probe.dll` into ONE process (`0` `spawn()`, `0` pipes).
- **Ephemeral `< 100 ms` WHP MicroVM Isolation:** Runs untrusted PR steps inside `whp-linux.dll` (`virtio-mmio` v2 + `alpine:latest` / `rolling-base`).
- **Remote HIL (Hardware-in-the-Loop) Display:** Streams live CI framebuffers (UEFI, Hyprland, GPU, Kitty RGBA, `<html-display>`) over opaque `\\.\pipe\b8g-hil-display` / NDJSON streams (`0` `127.0.0.1` HTTP IPC).

## Run Locally
```powershell
node distributions\github-runner\runner-core.mts --dry-run --hil=kitty
node distributions\github-runner\runner-core.mts --dry-run --ndjson
```

## Stream-Linked GitHub Actions Workflow Snippet
```yaml
jobs:
  b8g-hil:
    runs-on: [self-hosted, awesome-os-rolling-base]
    steps:
      - name: Stream-Link into AwesomeOs HIL Runner (Zero Checkout)
        run: node distributions/github-runner/runner-core.mts --job=${{ github.run_id }} --hil=kitty
```
