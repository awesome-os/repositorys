# 04 — Universal Display Stack & Native Terminal Integration (`b8g/display/sectium`)

AwesomeOs replaces `xterm`, `xterm.js`, `/usr/share/terminfo`, and ad-hoc SSH/shell workarounds (`kitten ssh`, `infocmp | tic`, `SetEnv TERM=...`) with one unified, capability-gated **Meta-Display** (`b8g/display/sectium`) shared across bare-metal UEFI, terminals, Skia 2D, and WHP/KVM VirtIO-GPU.

---

## 1. The 6-Tier Universal Meta-Display Ladder

Every display tier speaks the exact same `B8G_SI_OP_STREAM_PUSH` / `STREAM_PULL` contract and degrades deterministically via `negotiateDisplayMode(requested, hostMaxMode)` in [`sectium-display.mts`](../interface/display/sectium-display/sectium-display.mts):

| Mode | ID | `displayCapMask` | Input (`STREAM_PULL`) | Typical Target |
| :--- | :--- | :--- | :--- | :--- |
| **`vt100`** | `0` | `0b000001` | `tty-bytes` | Bare-metal serial (`ttyS0`), UEFI GOP (`uefi-tui.mts`), minimal SSH |
| **`vt220`** | `1` | `0b000011` | `tty-bytes` | DEC CSI/SGR scrolling regions & line drawing |
| **`ansi256`** | `2` | `0b000111` | `tty-bytes` | 256-color / 24-bit truecolor half-block (`▀`, `kitty-sink.mts`) |
| **`kitty`** | `3` | `0b001111` | `kitty-kkp` | Kitty Graphics RGBA (`f=32`) / PNG (`f=100`) + Kitty Keyboard (`CSI >5u`) |
| **`skia2d`** | `4` | `0b011111` | `pointer-dom` | Native HTML5 `<b8g-*>` browser context (`b8g/display/sectium`) |
| **`vmm-virtio`** | `5` | `0b111111` | `virtio-evdev` | WHP / KVM + `virtio-gpu` (2D / Venus Vulkan) + `virtio-input` (`interface/vmm/`) |

---

## 2. Zero-Transpilation Declarative `<b8g-*>` Templates (`display` Tag)

Instead of JSX + Babel + React + Ink, StealifyLang uses standard ES **Tagged Template Literals** ([`display-tag.mts`](../interface/display/sectium-display/display-tag.mts)) and a stripped-down `globalThis` surface ([`global-env.mts`](../interface/stealify-lang/global-env.mts)):

```ts
import { installStealifyGlobal } from '../../interface/stealify-lang/global-env.mts';

const { display } = installStealifyGlobal('ansi256');
const frame = display`
  <b8g-surface mode="vmm-virtio">
    <b8g-box title="AwesomeOs Meta-Display" width="54">
      <b8g-text bold>Declarative HTML5 + Terminal + GPU Unified</b8g-text>
      <b8g-canvas width="16" height="4" pixels=${rgbaBuffer} />
      <b8g-viewport backend="vmm-virtio" ref="b8g/display/sectium" />
    </b8g-box>
  </b8g-surface>
`;
```

Run the live multi-tier demo across `vt100`, `ansi256`, `kitty`, and `vmm-virtio`:
```powershell
node docs\examples\js-meta-display.mts
```

---

## 3. Native `xterm` Replacement & Zero-`terminfo` SSH Compatibility

Traditional `TERM=xterm-kitty` breaks on minimal Linux/BSD/router hosts that lack `kitty-terminfo`. AwesomeOs eliminates both the `terminfo` DB and the requirement for a normal POSIX shell:

1. **Capability Reflection (`modeFromTerm` / `displayCapMask`):** Any incoming `TERM` hint (`dumb`, `vt100`, `vt220`, `xterm-256color`, `xterm-kitty`, `b8g-skia`, `b8g-vmm-virtio`) maps directly to a bitmask and clamps to the host's real ceiling.
2. **Legacy TUI Bridge ([`vt-bridge.mts`](../interface/display/sectium-display/vt-bridge.mts)):** Unmodified TUIs (`agy`, `vim`, `btop`) write raw VT/CSI/OSC bytes into `createVtBridge()`, which renders into the `<b8g-surface>` cell grid and automatically answers the 6 standard startup probes on stdin (`STREAM_PULL`):
   - `CSI c` (DA1) → `\x1b[?62;22c`
   - `CSI ?u` (Kitty KKP query) → `\x1b[?5u`
   - `CSI ?2026$p` (Synchronized Output) → `\x1b[?2026;2$y`
   - `CSI ?2027$p` (Grapheme Clusters) → `\x1b[?2027;2$y`
   - `OSC 11;?` (Background Theme) → `\x1b]11;rgb:1111/1414/1818\x1b\\`
   - `CSI 6n` (Cursor Position DSR) → `\x1b[row;colR`

---

## 4. Central `.awesome-oci` Linking (`b8g/display/sectium`)

The native display runtime libraries (`chrome.dll`, `blink_core.dll`, `v8.dll`, `content.dll`, `skia.dll`, `dxcompiler.dll`, `resources.pak`) are SHA-512 indexed under `b8g/display/sectium` in root `.awesome-oci/` (`--index-only` with zero GB duplication until materialized):

```powershell
node interface\display\sectium-display\sectium-oci-link.mts
```

---

## 5. Declarative HTML with `oci-ref` CAS / `RunMain` Loaders (`htmlb8g.mts`)

[`interface/display/sectium-display/htmlb8g.mts`](../interface/display/sectium-display/htmlb8g.mts) uses standard HTML5 Custom Elements (`<html-display>`, `<html-box>`, `<html-text>`, `<html-canvas>`, `<html-viewport>`, `<html-table>`, `<html-run>`, `<html-launch>`) paired with human-readable **`oci-ref`** attributes backed by central `.awesome-oci/` CAS & `B8G-SI` (zero HTTP / `B8G016` compliant):

| HTMX (`hx-*`) | AwesomeOs HTML (`oci-*`) | Role |
| :--- | :--- | :--- |
| `hx-get="/api"` | **`oci-ref="b8g/display/sectium"`** | Resolve & SHA-512-verify unit/manifest from central `.awesome-oci/` |
| `hx-post="/run"` | **`<html-run oci-ref="sysroot/lattice-b8g#main" />`** | Execute `component.v3` via `RunMain` (fails closed on passive `volume.v1`) |
| `hx-trigger="load"` | **`oci-trigger="load"`** | Trigger hydration on mount or stream event |
| `hx-target="#slot"` | **`oci-target="#slot"`** | Swap resolved content into target `<html-box id="slot">` |
| `hx-swap="innerHTML"` | **`oci-swap="inner \| append"`** | Declarative swap across both terminal and browser context |

Back to: **[Table of Contents](./README.md)** · **[Chapter 03 — Boot Editions & Raw Internals](./03-boot-and-internals.md)**
