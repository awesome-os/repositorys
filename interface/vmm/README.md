# `interface/vmm/` — Portable `WHP`/`KVM` + 7 VirtIO + Vulkan Layer

Clean, incremental home for AwesomeOs's portable Linux desktop VMM (`b8g-vmm`), evolving in two deliberate phases:

1. **Path A (Reproducible Oracle):** Hash-pinned `WINQ-EMU` (`WHPX` + `virtio-vga-gl` + `venus=on`) launcher driving an unmodified Omarchy rootfs to establish live FPS, boot-time, and input-latency baselines. See [`distributions/try-omarchy-windows/docs/FINDINGS.md`](../../distributions/try-omarchy-windows/docs/FINDINGS.md) and [`guest-build/runtime.lock.json`](../../distributions/try-omarchy-windows/guest-build/runtime.lock.json).
2. **Path B (Sovereign Pure-C11 `b8g-vmm`):** Minimal `WinHvPlatform.dll` + `/dev/kvm` VMM compiled with `b8g-cc.exe` (LLVM 22, zero QEMU, zero Go, zero MSYS2) implementing the 7 OASIS VirtIO devices (`virtio-blk`, `virtio-rng`, `virtio-input`, `virtio-gpu` 2D/Venus, `virtio-snd`, `virtio-fs`, `virtio-net`).

## Milestone A0 / B1 Foundation: Zero-SDK WHP Probe

Compiles with self-hosted `b8g-cc.exe` (`-Werror`, zero WDK `.lib` dependencies) and verifies both `WHvGetCapability` and live 1-vCPU partition creation/teardown:

```powershell
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror `
  interface\vmm\whp-probe.c -o interface\vmm\whp-probe.exe
.\interface\vmm\whp-probe.exe
```
