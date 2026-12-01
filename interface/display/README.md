# `interface/display/` — Unified 3-Tier Display Stack

All display tiers share the zero-bloat, `erasableSyntaxOnly: true` AwesomeOs contract:

| Tier | Module | Role |
| :--- | :--- | :--- |
| **Tier 0 — Bare-Metal** | [`uefi-tui.mts`](./uefi-tui.mts) (+ `b8g-fb.h` GOP/`fb0`) | Zero-dependency lo-res `80x25` / `640x480` VT100/ANSI boot & setup console (`renderB8gBootScreen`). |
| **Tier 1 — Terminal** | [`kitty-sink.mts`](./kitty-sink.mts) | Pure-TS Kitty Graphics Protocol (`f=32` RGBA / `f=100` PNG, 4096 B base64 chunks, zero `node:*`) + 24-bit ANSI half-block (`▀`) fallback. |
| **Tier 2 — Hardware Appliance** | [`sectium-display/`](./sectium-display/sectium-display.mts) *(formerly `chromium-baseline`)* | VMM-like host-to-display resource-sharing link (dual `command`/`display` isolation, 3-bit wake leases, damage rects) backed by SHA-512-indexed `sectium/display-win64` in central `.awesome-oci/` ([`sectium-oci-link.mts`](./sectium-display/sectium-oci-link.mts)). |

## Quick Verify (`sectium-display`)

```powershell
# 1. Compile pure StealifyLang sectium-display to bare-metal .b8g and boot live
.\compiler\out\oci\bin\stealify-build.exe interface\display\sectium-display\sectium-display.mts interface\display\sectium-display\.tmp.b8g
.\compiler\out\oci\bin\b8g-boot.exe interface\display\sectium-display\.tmp.b8g

# 2. Resolve & verify core Sectium display libraries from central .awesome-oci/
node interface\display\sectium-display\sectium-oci-link.mts
```
