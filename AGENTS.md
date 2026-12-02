# AwesomeOs — Clean Monorepo Agent Contract (`AGENTS.md`)

> **Status:** Authoritative Root Agent Guide for `e:\awesome-os-repositorys`  
> **Architecture Spec:** [`ARCHITECTURE.md`](ARCHITECTURE.md) · **Docs Book:** [`docs/README.md`](docs/README.md) (`01`..`03`)  
> **Role:** `awesome-os-repositorys` is the clean, post-Neumann AwesomeOs monorepo that legacy `awesome-os` subsystems are being ported into. Never import legacy `holo-*`, `.b8p`, `node-gyp`, Zig, or POSIX bloat here.

---

## 1. Strict 4-Unit Dependency DAG

Dependencies point **strictly downward** — zero upward or cyclic imports:

```text
interface/     ← Ecosystem adapters: stealify-lang, display, ai-sandboxes (agy-box, native-ai-sandbox), core/{b8g-kernel,wasi,chromium}
    ↓
sysroot/       ← ONE freestanding sysroot: b8g-c + 5-verb B8G-SI + 32-byte 7-axis b8g-lattice (zero POSIX)
    ↓
kernel/        ← Pure freestanding C11 ABI (b8g-abi.h), microkernel (b8g-kernel.c), b8g-isa/b8g-cpu, shared boot/ (zero libc, zero OS headers)

compiler/      ← Self-hosted pure-C11 LLVM 22 toolchain (b8g-cc, b8g-build, stealify-build, b8g-ls, b8g-diff, b8g-snapshot, b8g-boot)
bootstrap-c/   ← C11 headers stamped directly from StealifyLang (interface/stealify-lang/stamp-bootstrap-c.mts)
docs/          ← Unified 3-chapter book (01..03) + runnable examples/
distributions/ ← Portable Linux/Windows desktop distribution targets (omakub, try-omarchy-windows)
```

---

## 2. Non-Negotiable Paradigm Invariants

1. **No privilege traps or stack-swapping context switches:** A syscall is a 64-byte Mode B ring entry (`b8g_ring_entry_t`) naming a `cap_handle` slot dispatched run-to-completion. Never add `ecall`/trap assembly to `kernel/b8g-kernel.c`.
2. **Externalized `b8g-lattice` (fail closed):** `kernel/b8g-kernel.c` enforces nothing on its own and fails closed without `b8g_guard_vtable_t`. All 7-axis lattice checks ($P_{\text{eff}} = P_{\text{caller}} \sqcap P_{\text{req}}$) live in `sysroot/lattice.mts` / `sysroot/include/b8g-lattice.h` (stamped to `bootstrap-c/include/b8g-lattice-eval.h`). Never reintroduce `b8g-policy` naming.
3. **Zero-zombie lifecycle:** Tasks are consumer-counted (`b8g_kernel_retain` / `b8g_kernel_release`). Last release wipes RAM in place and bumps generation.
4. **Single `.b8g` Volume / Container format (`B8G_VTABLE_MAGIC_V3`) & Central `.awesome-oci/` CAS:** Passive = Volume (`application/vnd.b8g.volume.v1`, which may nest child volumes); with `b8g-lattice` = Runnable Container (`application/vnd.b8g.component.v3`); toolchains/VMM runtimes = `application/vnd.b8g.toolchain.v1`; mutated state = Btrfs-style CoW diff (`b8g-diff`, `b8g-snapshot`, `application/vnd.b8g.arena-checkpoint.v3` OCI Referrer). All blobs and materialized images live in the **single root `e:\awesome-os-repositorys\.awesome-oci\`** OCI 1.1 CAS (`blobs/sha512/`, `blobs/sha256/`, `index.json`, `images/`) — never scatter ad-hoc `.cache/` or per-subdirectory `.awesome-oci/` duplicates. Content kinds (`bin`, `txt`, `exe`, `vol`) are always byte-detected, never extension-guessed.
5. **5-verb `B8G-SI` replaces WASI as core:** `CAS_READ`, `STREAM_PUSH`, `STREAM_PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`. WASI (`interface/core/wasi/` + zero-Node `b8g-wasi.mts`) is strictly a legacy compatibility adapter layered above `B8G-SI`.
6. **Author in StealifyLang + Template Literals → Reversible C Materialization:** Author protocol math, state machines, ABI tables, and host bindings in compact pure StealifyLang (`.mts`) using template string literals (``b8g`...` ``, ``cc`...` ``, and deterministic stampers like `stamp-bootstrap-c.mts`) to cut code size and audit time. Pure `.mts` compiles directly to bare-metal `.b8g` (`stealify-build`) and **reversibly materializes** legacy `.h`/`.c` files with SHA-512 provenance when needed by C/OS toolchains. Centralize all host Node imports inside `interface/stealify-lang/host-node.mts`; core StealifyLang modules, `b8g-tag.mts`, `b8g-wasi.mts`, `node-b8g.mts`, and `interface/display/` sinks must remain zero-Node.
7. **Zero WSL / Zero Zig / Zero `npx`:** Compile natively on Windows 11 PowerShell using `.\compiler\out\oci\bin\b8g-cc.exe`, `b8g-build.exe`, and `stealify-build.exe` (self-hosted LLVM 22). Never use `npx` (use `pnx` if a package runner is ever needed) and never invoke `wsl` for builds.
8. **Zero local HTTP IPC (`B8G016`):** Local IPC uses `B8G_ARENA_V1` rings (`STREAM_PUSH`/`STREAM_PULL`), OS named pipes, or virtio/stdio — never `127.0.0.1` HTTP servers.

---

## 3. Canonical Toolchain & 6 Aligned `b8g-boot-*` Editions

All tools live in `compiler\out\oci\bin\`:
- **Build & CAS:** `stealify-build.exe`, `b8g-build.exe` (`--target=b8g-b8g|b8g-si|v8|c11`, `--cas`, `--store=flat`, `gate`, `check --verify-cas`), `b8g-cc.exe` (`--target=x86_64-b8g|aarch64-b8g|riscv64-b8g|wasm32-b8g`).
- **Inspect & Snapshot:** `b8g-ls.exe`, `b8g-inspect.exe`, `b8g-diff.exe`, `b8g-snapshot.exe` (`--restore`), `b8g-run.exe`.
- **Boot (`b8g-boot.exe`):** Materialize only what you target:
  - Native host (`b8g-boot init.b8g`)
  - Bare-metal UEFI (`b8g-boot --uefi init.b8g --out=...iso`)
  - Legacy OCI / `wslc` (`b8g-boot --libcontainer init.b8g --out=...tar`)
  - Web / WASM (`b8g-boot --web --out=b8g-boot.wasm`)
  - Node.js (`b8g-abi.node` + `b8g-jit.dll`) & V8 (`--target=v8`)

---

## 4. Verification Gates (Run Before Committing)

Run from `E:\awesome-os-repositorys` in PowerShell:

```powershell
$bin = '.\compiler\out\oci\bin'

# 1. Self-hosted CAS & 3-gate SHA-512 check (ABI / AST / impl)
& "$bin\b8g-build.exe" check --verify-cas
& "$bin\b8g-build.exe" gate kernel\b8g-kernel.c --freestanding

# 2. C11 freestanding & runtime test suites (-Werror)
& "$bin\b8g-cc.exe" -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c kernel\b8g-kernel-test.c -o kernel\ktest.exe; .\kernel\ktest.exe
& "$bin\b8g-cc.exe" -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-si.c sysroot\b8g-c-test.c -o sysroot\ctest.exe; .\sysroot\ctest.exe
& "$bin\b8g-cc.exe" -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-lattice-test.c -o sysroot\lattice-test.exe; .\sysroot\lattice-test.exe
& "$bin\b8g-cc.exe" -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinterface\core\wasi kernel\b8g-kernel.c sysroot\b8g-si.c interface\core\wasi\wasi-host.c interface\core\wasi\wasi-test.c -o interface\core\wasi\wtest.exe; .\interface\core\wasi\wtest.exe

# 3. StealifyLang Node ESM == Tier-1 JIT parity & AI sandbox tests
node docs\examples\verify-stealify-suite.mts
node --test interface\ai-sandboxes\native-ai-sandbox\sandbox.test.mts
```

---

## 5. Workspace Skills (`.agents/skills/`)

- **`stealifylang`** — Writing, compiling (`stealify-build` → bare-metal `.b8g`, zero C/LLVM), stamping (`stamp-bootstrap-c.mts`), and verifying clean StealifyLang (`.mts`) modules with 100% `Node.js ESM == Tier-1 JIT` parity.
- **`b8g-swarm-streams`** — Hierarchical Swarm-of-Swarms orchestration with `wedge (^)` disjoint DAG cells (`kernel/`, `sysroot/`, `compiler/`, `interface/`, `docs/`, `distributions/`), `B8G-SI` stream compression, and `b8g-build gate` verification.
- **`b8g-microkernel-stealify`** — `B8G-SI`, `b8g-lattice`, `.b8g` Volumes/CoW snapshots, `b8g-wasi.mts`, `node-b8g.mts`, 3-tier Display Stack, and `agy-box`.
- **`b8g-build-toolchain`** — Pure-C11 LLVM 22 `b8g-cc`, `b8g-build`, `stealify-build`, `--target=<arch>-b8g`, 3-gate SHA-512 ABI/AST/impl checks, and flat OCI 1.1 CAS.

---

## 6. SystemDev (`lo` / `stealify-linker`) vs. JS Dev (Userland) Boundary

NEVER mix `lo` and Node.js. AwesomeOs enforces a strict two-ring separation documented in [`docs/06-systemdev-vs-jsdev-boundary.md`](docs/06-systemdev-vs-jsdev-boundary.md):

- **SystemDev (Ring-1 — `lo` + `b8g-lo-abi.h`):** Owns raw pointers, `B8G_ARENA_V1` `SharedArrayBuffer` backing stores, `dlopen`/`LoadLibrary`, `WinHvPlatform.dll`, `vulkan-1.dll`, `virtio-mmio`, `b8g_klog_t`, and C11 `.dll`/`.so` modules (`b8g-display-win32.dll`, `whp-linux.dll`, `b8g-wasi.dll`, `vk-probe.dll`). Zero `node:*`, zero `npm`, zero `child_process`.
- **JS Dev (Ring-3 — Ergonomic Userland):** Pure TypeScript / StealifyLang / `<html-display>` / Node-compat apps (`interface/display/`, `interface/shells/`, `distributions/`). Never touches raw pointers, memory offsets, or FFI handles — consumes only clean capability objects across `host-lo.mts` / `host-runtime.mts`.
