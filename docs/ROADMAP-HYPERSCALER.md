# AwesomeOs Epic HyperScaler Roadmap

> **North Star:** One portable, capability-gated **B8G HyperScaler** (`WHP` on Windows · `KVM`/AVF on Android & Linux · `B8G-SI` + 7 OASIS VirtIO + Vulkan) running **Omarchy**, **ARM Linux Steam (ChromeOS Borealis)**, and **AOS Android** at native speed — unified under `b8g/display/sectium`, central `.awesome-oci/` CAS, and `b8g-vm-runner` WASI/WASM & `B8G_ARENA_V1/V3` bridges.

---

## 1. Multi-Capset GPU Strategy (`virtio-gpu` One Bus, Three Capsets)

Because our target matrix spans **Linux desktops (Omarchy/Borealis)**, **Android VMs (AOS)**, and **proprietary NVIDIA / AMD / Intel / ARM hosts**, `interface/vmm/` exposes **one** `virtio-gpu` transport with pluggable capsets:

| Capset | Best For | Why |
| :--- | :--- | :--- |
| **`CAPSET_GFXSTREAM`** (`Vulkan` + `GLES`) | **AOS Android guests** & **NVIDIA / macOS hosts** | Native Vulkan + GLES forwarding; no `VK_EXT_image_drm_format_modifier` friction on proprietary NVIDIA drivers. |
| **`CAPSET_VENUS`** (`vulkan-virtio`) | **Omarchy & Steam Borealis (Linux)** | First-class upstream Mesa `vulkan-virtio` + Zink; proven on Windows WHPX via `WINQ-EMU`. |
| **`B8G-GPU`** (`B8G_SI_OP_STREAM_PUSH`) | **Native `.b8g` & `b8g/display/sectium`** | Zero 400-call Vulkan serialization; direct coarse `B8G_ARENA_V1/V3` surface + swapchain presentation. |

---

## 1.1 Web (`oci-kernel.wasm`) ↔ Native (`WHP`/`KVM`) Execution Duality

The same guest rootfs and `b8g/display/sectium` (`oci-b8g-html`) UI run across both Web and Native hosts without changing the guest contract:

| Subsystem | Web / Browser (`oci-kernel.wasm` + `b8g-boot.wasm`) | Native Windows / Linux / Android (`b8g-vmm`) |
| :--- | :--- | :--- |
| **CPU Execution** | `oci-kernel.wasm` (`pithings/unkernel`-compatible `arch/wasm` + `kwemu` Wasm JIT + JSPI) | Hardware virtualization: **`WHP`** (`WinHvPlatform.dll`) / **`KVM`** (0 JSPI, 0 V8) |
| **Storage (`kwblk` / `virtio-blk`)** | `capability-matrix.mts`: `OPFS` / `File Picker` / `IndexedDB` / `WASM-SQLite` | Central `.awesome-oci/` SHA-512 CAS + sparse NTFS/ext4 CoW |
| **Display (`wland` / `virtio-gpu`)** | [`oci-kernel-adapter.mts`](../interface/kernel/oci-kernel-adapter.mts) → `b8g/display/sectium` (`<canvas>` WebGPU / Canvas2D) | `b8g/display/sectium` + `vulkan-1.dll` (`VK_KHR_win32_surface`, `gfxstream`/`Venus`/`B8G-GPU`) |
| **Console (`tty`)** | [`vt-bridge.mts`](../interface/display/sectium-display/vt-bridge.mts) (zero `xterm`, zero `terminfo`) | Same [`vt-bridge.mts`](../interface/display/sectium-display/vt-bridge.mts) + `kitty-sink.mts` + `uefi-tui.mts` |

---

## 2. Roadmap Checklist

### Phase 1 — Windows Support (`WHP` + `vulkan-1.dll` + 7 VirtIO)
- [x] **M0:** Zero-SDK pure-C11 `WinHvPlatform.dll` 1-vCPU partition probe ([`interface/kernel/whp-probe.c`](../interface/kernel/whp-probe.c)) + `vulkan-1.dll` probe ([`vk-probe.c`](../interface/kernel/vk-probe.c)) + 7-VirtIO → `B8G-SI` StealifyLang contract ([`virtio-vmm.mts`](../interface/kernel/virtio-vmm.mts))
- [x] **B1:** Zero-QEMU, zero-SDK pure-C11 WHP hypervisor ([`interface/kernel/whp-run-serial.c`](../interface/kernel/whp-run-serial.c), materialized from `stamp-vmm-c.mts`) executing real x86 guest code, trapping `COM1` (`0x3F8`) serial I/O exits, and halting cleanly on `HLT`
- [ ] Run native graphical POSIX stacks in a VM on Windows
  - [ ] Demo: **Omarchy** running at native speed on Windows AwesomeOs HyperScaler (Path A `WINQ-EMU` oracle → Path B pure-C11 `b8g-vmm`)
  - [ ] Demo: **ARM Linux Steam Client (ChromeOS Borealis)** running at native speed
  - [ ] Demo: **AOS Android Native Stack** running at native speed on Windows (`CAPSET_GFXSTREAM`)

### Phase 2 — Android Support (`KVM` / AVF + ARM64 Vulkan + 7 VirtIO)
- [ ] Run native graphical POSIX stacks on AOS Android
  - [ ] Demo: **Omarchy** running at native speed on Android AwesomeOs HyperScaler
  - [ ] Demo: **ARM Linux Steam Client (ChromeOS Borealis)** running at native speed
  - [ ] Demo: **AOS Android Native Stack** nested / portable parity

### Phase 3 — MasterPieces (`Arch: B8G` · `OS: B8G` · `ISA: B8G-SI`)
- [ ] Rebase HyperScaler stack onto `Arch: B8G`, `OS: B8G`, `ISA: B8G-SI`
  - [ ] Expose legacy WASI + WASM bridges over `B8G-SI` (`interface/core/wasi/b8g-wasi.mts`):
    - [ ] `b8g-vm-runner --volume=.:/home/omarchy/Projects omarchy.wasm`
    - [ ] Offer `omarchy.wasm` (packaged in central `.awesome-oci/`)
    - [ ] Offer `steam-borealis-arm64.wasm`
    - [ ] Offer `aos-android.wasm`
- [ ] Improve HyperScaler Usability & Bridges (Zero HTTP-IPC / `B8G016` compliant):
  - [ ] **CLI:** `aos-vm` (pure StealifyLang + central `.awesome-oci/` CAS)
  - [ ] **GUI:** `aos-vm-gui` (declarative ``display`<b8g-surface>` `` on `b8g/display/sectium`)
  - [ ] **PIPES:** `aos-vm-socket` (`\\.\pipe\b8g-*` namedPipe & Unix/mTLS netSocket + CDP bridge)
  - [ ] **SHARED:** `aos-vm-socket` `SharedArrayBuffer` formatted as `B8G_ARENA_V1` / `V3+`

### Phase 5 — `b8g-media-fx` (Low-Wattage Vulkan Video Matting & Pure-C11 Audio FX)
- Replace 134 W always-on proprietary camera utilities (e.g., NVIDIA Broadcast at ~78% SM) with zero-copy `B8G-GPU` pipelines:
  - [ ] **Portable Vulkan Compute Matting (`CAPSET_B8G_GPU`):** Lightweight FP16/INT8 RVM / MODNet mask at `256×144`–`384×216` + Vulkan guided-filter upsample shader + adaptive frame-skip & auto-pause when no consumer reads the stream (`~5–8%` GPU / `20–30 W` on RTX 4060 Ti, portable to AMD/Intel/Apple/Android).
  - [ ] **Pure-C11 Audio Noise Removal:** Freestanding RNNoise / DeepFilterNet (`< 1%` single CPU core, `0 W` GPU).
  - [ ] **Optional RTX Maxine / TensorRT C-ABI Plugin:** Dynamically loaded `nvVFX`/`nvAFX` (`LoadLibraryA`, zero SDK in repo) with strict FPS cap and consumer-gated inference.

