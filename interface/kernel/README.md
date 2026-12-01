# `interface/kernel/` — Legacy OS & VMM Kernel Adapters (`WHP`/`KVM` + 7 VirtIO + `oci-kernel.wasm`)

AwesomeOs's core **`b8g-compute-engine`** (`kernel/` + `sysroot/B8G-SI`) is 100% freestanding (`Arch: b8g` runs with zero POSIX kernel). Legacy OS kernels (Linux/Omarchy, ARM Steam Borealis, AOS Android, `oci-kernel.wasm`) plug in strictly here as optional `interface/kernel/` adapters over `B8G-SI`:

1. **Path A (Reproducible Oracle):** Hash-pinned `WINQ-EMU` (`WHPX` + `virtio-vga-gl` + `venus=on`) launcher driving an unmodified Omarchy rootfs to establish live FPS, boot-time, and input-latency baselines. See [`distributions/try-omarchy-windows/docs/FINDINGS.md`](../../distributions/try-omarchy-windows/docs/FINDINGS.md) and [`guest-build/runtime.lock.json`](../../distributions/try-omarchy-windows/guest-build/runtime.lock.json).
2. **Path B (Sovereign Pure-C11 `b8g-vmm`):** Minimal `WinHvPlatform.dll` + `/dev/kvm` VMM compiled with `b8g-cc.exe` (LLVM 22, zero QEMU, zero Go, zero MSYS2) implementing the 7 OASIS VirtIO devices aligned directly onto the 5 native `B8G-SI` verbs (`virtioToB8gSiOp` in [`virtio-vmm.mts`](./virtio-vmm.mts)):
   - `virtio-blk`, `virtio-fs` → `B8G_SI_OP_CAS_READ` (+ CoW arena delta)
   - `virtio-gpu`, `virtio-input`, `virtio-snd`, `virtio-net`, `ttyS0` → `B8G_SI_OP_STREAM_PUSH` / `STREAM_PULL`
   - `virtio-rng` → `B8G_SI_OP_ENTROPY`
   - VBlank / guest clock → `B8G_SI_OP_TIME_NOW`
   - Poweroff / zero-zombie teardown → `B8G_SI_OP_RELEASE`
3. **Web / WASM Companion ([`oci-kernel-adapter.mts`](./oci-kernel-adapter.mts)):** Maps `oci-kernel` (`pithings/unkernel`-compatible `arch/wasm` + `kwemu`) `kwblk`, `kwnet`, `wland`, and `tty` imports directly onto `capability-matrix.mts` + `b8g/display/sectium` (`oci-b8g-html`) + `vt-bridge.mts` for zero-hypervisor browser execution.

## Milestone A0 / B1 Foundation: Zero-SDK WHP Probe

Compiles with self-hosted `b8g-cc.exe` (`-Werror`, zero WDK `.lib` dependencies) and verifies both `WHvGetCapability` and live 1-vCPU partition creation/teardown:

```powershell
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror `
  interface\vmm\whp-probe.c -o interface\vmm\whp-probe.exe
.\interface\vmm\whp-probe.exe
```
