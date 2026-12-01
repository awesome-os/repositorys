---
name: b8g-microkernel-stealify
description: >-
  Mandatory skill for working with the clean AwesomeOs microkernel (kernel/), 5-verb B8G-SI
  sysroot, 7-axis b8g-lattice, .b8g Volumes and CoW snapshots, StealifyLang (b8g/cc tags,
  host-node.mts), zero-Node b8g-wasi.mts / node-b8g.mts, 3-tier Display Stack (b8g-fb.h /
  B8G_DISPLAY_V1), and AI sandboxes (agy-box, native-ai-sandbox) in e:\awesome-os-repositorys.
---

# B8G Microkernel, `B8G-SI`, `b8g-lattice` & StealifyLang Protocol

> **Authoritative Spec:** [`ARCHITECTURE.md`](../../../ARCHITECTURE.md) · **Docs:** [`docs/01-getting-started.md`](../../../docs/01-getting-started.md) · [`docs/02-stealify-and-js.md`](../../../docs/02-stealify-and-js.md) · [`docs/03-boot-and-internals.md`](../../../docs/03-boot-and-internals.md)

---

## 1. Core Primitives (No Legacy Bloat)

| Layer | Canonical Files | Key Contract |
| :--- | :--- | :--- |
| **Microkernel** | `kernel/b8g-abi.h`, `kernel/b8g-kernel.c`, `kernel/b8g-isa.h`, `kernel/b8g-cpu.c` | Freestanding C11 (`0` libc, `0` OS headers). Mode B 64-byte ring entries (`b8g_ring_entry_t`), consumer-counted zero-zombie RAM wipe (`b8g_kernel_retain`/`release`), fails closed without `b8g_guard_vtable_t`. |
| **Shared Boot Core** | `kernel/boot/b8g-boot.h`, `uefi-boot.c`, `linux-boot.c`, `web-boot.c` | Single freestanding boot core reused across 6 aligned `b8g-boot-*` editions (host, UEFI ISO, `libcontainer`/`wslc` OCI tar, Web/WASM, Node, V8). Enforces `init → readiness(caps) → main(caps)` + nested `vol` materialization. |
| **Sysroot (`B8G-SI`)** | `sysroot/include/b8g-si.h`, `sysroot/b8g-si.c`, `sysroot/include/b8g-c.h` | Post-POSIX successor to WASI with 5 capability-gated verbs: `CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`. |
| **Execution Lattice** | `sysroot/lattice.mts`, `sysroot/include/b8g-lattice.h`, `bootstrap-c/include/b8g-lattice-eval.h` | 32-byte 7-axis admissibility gate ($P_{\text{eff}} = P_{\text{caller}} \sqcap P_{\text{req}}$: Boundary, Display, Lifetime, Transport, Caps/Epoch/Tenant, Locality, Persona). Re-stamp C11 headers via `node interface/stealify-lang/stamp-bootstrap-c.mts`. |
| **`.b8g` Format & CoW** | `compiler/b8g-build/src/oci/oci-volume.h` | Single 64-byte-aligned Volume/Container slab (`B8G_VTABLE_MAGIC_V3`), byte-detected kinds (`bin`/`txt`/`exe`/`vol`), Btrfs-style seed + CoW diff (`b8g-diff`, `b8g-snapshot --restore`, tombstone support). |

---

## 2. StealifyLang & Zero-Node Runtime Adapters (`interface/`)

- **Erasable Machine Scalars:** Import `bool`, `i32`, `u32`, `i64`, `u64`, `f64` from `interface/stealify-lang/types.mts` and canonical constants from `interface/stealify-lang/constants.mts` (zero `#define`, zero `@` decorators).
- **Centralized Host Boundary:** All `node:*` imports MUST live in `interface/stealify-lang/host-node.mts`. Never import `node:fs`/`node:path`/`node:child_process` directly in core StealifyLang or runtime modules.
- **Inline Native Templates:**
  - ``b8g`...` `` (`interface/stealify-lang/src/b8g-tag.mts`) — zero-LLVM, zero-Node Tier-1 x86_64 W^X JIT over `b8g-jit.dll`.
  - ``cc`...` `` (`interface/stealify-lang/index.mts`) — inline C++20 cached by SHA-512 in flat OCI CAS.
- **Zero-Node Runtimes:**
  - `interface/core/wasi/b8g-wasi.mts` — Wasmer replacement over `B8G-SI` (`runWasi()`, `mountB8gVolume()`).
  - `interface/core/b8g-kernel/nodejs/node-b8g.mts` — zero-Node `B8G-SI` runtime exposing familiar `fs`/`crypto`/`process` over `.b8g`.
- **3-Tier Display Stack:**
  - `interface/display/kitty-sink.mts`, `interface/display/uefi-tui.mts`, `b8g-fb.h` (VT100+Kitty GOP/`fb0`, `B8G_DISPLAY_V1`, zero-Node sinks).
- **AI Sandboxes:**
  - `interface/ai-sandboxes/native-ai-sandbox/` — consumer facade with bundled `b8g-boot`.
  - `interface/ai-sandboxes/agy-box/` — unmodified `agy` linux-amd64-musl seed + black-box `agy-surface.json` (`extract-surface.mts`) mapping TUI/KKP, ACP/stream-json, MCP, and 75 Linux syscalls to `B8G-SI`.

---

## 3. Quick Verification

```powershell
# Node ESM == Tier-1 JIT parity across all canonical StealifyLang modules
node docs\examples\verify-stealify-suite.mts

# Native AI sandbox unit tests
node --test interface\ai-sandboxes\native-ai-sandbox\sandbox.test.mts
```
