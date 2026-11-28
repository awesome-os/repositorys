# AwesomeOs Architecture (`awesome-os-repositorys`)

> **Read this first** (humans & AI agents). This document explains the exact design paradigm,
> strict layering, and intentional non-goals of AwesomeOs so you never mistake deliberate
> post-Neumann choices for "missing POSIX features".

---

## 1. The Paradigm (Read Before Critiquing)

AwesomeOs is a **RAM-only, capability-based, post-Neumann operating system**:

1. **No privilege traps, no stack-swapping context switches:**
   A "syscall" is a 64-byte ring entry (`b8g_ring_entry_t`) naming a `cap_handle` slot in that task's
   private capability table, dispatched directly to a run-to-completion handler. Do **not** "fix"
   `kernel/b8g-kernel.c` by adding `ecall` trap handlers or CPU register context-switch assembly.
2. **Zero ambient authority & externalized policy:**
   `kernel/b8g-kernel.c` enforces **nothing** on its own and **fails closed** without an injected
   `b8g_guard_vtable_t`. All policy — the 7-tuple context gate $\mathcal{C}_{\text{cloud}}$,
   constant-time capability bitmask `((token & mask) ^ mask) == 0`, $S^3$ quaternion reversible
   rollback, and back-propagated revocation chains — lives **outside** `kernel/` and plugs in via
   `b8g_guard_vtable_t`.
3. **Zero-zombie lifecycle:**
   Tasks are consumer-counted (`b8g_kernel_retain` / `b8g_kernel_release`). When the last consumer
   releases, the kernel discards queued work, zeroes the task's RAM in place, bumps its generation,
   and notifies `guard.on_unloaded()`. Zombie processes are structurally impossible.
4. **Auto-snapshottable `.b8g` core format (Btrfs-style seed volume + CoW diff, no V8 snapshot boilerplate):**
   Startup is already `< 0.4 ms` without fragile V8 heap-snapshot pipelines — because the **`.b8g` format itself is natively auto-snapshottable**. Like a **Btrfs seed volume + self-deduplicating copy-on-write diff**, every `.b8g` slab is an immutable, 64-byte-aligned CAS image (`B8G_ARENA_V1` + SHA-512 blobs): live warm-RAM state or updates only emit the changed SHA-512 blocks as a tiny diff referencing the immutable seed `.b8g` (`arena-checkpoint.v3` OCI Referrer), giving instant clone, resume, and $O(1)$ rollback automatically.
5. **Install = Run ($O(1)$) via OCI 1.1 CAS (Zero Tarballs):**
   An OCI 1.1 store (`blobs/sha512/` + `index.json`) is the single content-addressed registry for
   toolchains, compiled components, immutable `b8g_si_blob_t` assets, and 64-byte-aligned
   `B8G_ARENA_V1` cold/warm checkpoints.

---

## 2. Strict 4-Unit Dependency DAG

Dependencies point strictly downward — no upward or cyclic imports:

```
interface/     ← Legacy & ecosystem boot adapters (WASI, Node.js, V8, Sectium)
    ↓
sysroot/       ← ONE sysroot: b8g-c + 5-verb B8G-SI + 32-byte 7-tuple context gate (zero POSIX)
    ↓
kernel/        ← Pure freestanding C11 ABI (b8g-abi.h) + microkernel (b8g-kernel.c) (zero deps)

compiler/      ← Pure C11 LLVM 22 toolchain (b8g-cc + holo-compiler + oci-index.json)
```

| Directory | Owns | Must NEVER Depend On |
| :--- | :--- | :--- |
| [`kernel/`](kernel/README.md) | `b8g-abi.h` (Component ABI v2 `'LOAB'` + `B8gAbiHeader` v3 + `b8g_task_arena_t` + `b8g_ring_entry_t` + `b8g_task_spec_t` + Mode B ring helpers), `b8g-abi.hpp`, freestanding `b8g-kernel.c`, `b8g-isa.h` / `b8g-cpu.c` (`b8g-b8g` ISA), aligned [`boot/`](kernel/README.md#aligned-boot-stack-kernelboot) (`b8g-boot.h` + `uefi-boot.c` + `linux-boot.c`) | libc, OS headers, POSIX, WASI, V8, Node, HTTP, policy logic |
| [`sysroot/`](sysroot/README.md) | Single AwesomeOs sysroot (`b8g-c`): 5 native post-POSIX verbs (`B8G-SI`: `CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`) + 32-byte execution policy gate (`b8g-policy.h`) | `interface/` (WASI, Node, V8, POSIX), host OS SDKs |
| [`interface/`](interface/README.md) | Adapters & language bridges: [`interface/stealify-lang/`](interface/stealify-lang/README.md) (zero-Node `b8g\`...\`` + C++20 `cc\`...\`` + `constants.mts`), [`interface/core/b8g-kernel/`](interface/core/b8g-kernel/README.md) (`COMPONENT_MODULE`, `b8g-abi.node`, `lo/node-abi`), [`interface/core/wasi/`](interface/core/wasi/README.md) (WASI Preview 1 over B8G-SI) | Direct host syscalls bypassing `kernel/` + `sysroot/` |
| [`compiler/`](compiler/README.md) | Pure C11 `b8g-cc` driver + multicall `holo-compiler` (`--target=b8g-b8g\|b8g-si\|v8\|c11`, `holo-build`, `holo-inspect`, `holo-run`, `b8g-ls`, `b8g-boot`, `holo-jit.dll`, `holo-index.mts` dynamic `volume.b8g`) + 4 StealifyLang target adapters (`x64`, `arm64`, `rv64`, `wasm32`) | PowerShell, Node, Zig, OpenSSL |
| [`docs/`](docs/README.md) | End-user guides & runnable examples ([`JS-TS-QUICKSTART.md`](docs/JS-TS-QUICKSTART.md), [`examples/js-consume-native.mts`](docs/examples/js-consume-native.mts)) | Internal build scripts |

---

## 3. `B8G-SI`: The Post-POSIX Successor to WASI

**`B8G-SI`** ([`sysroot/include/b8g-si.h`](sysroot/include/b8g-si.h), [`sysroot/b8g-si.c`](sysroot/b8g-si.c))
is the **canonical native System Interface of AwesomeOs** — designed directly as the post-POSIX
successor to WASI (Preview 1 & Preview 2).

- **Why not WASI as the core?** WASI Preview 1 replicates 1970s POSIX (mutable path trees, seekable
  FDs, `errno`, synchronous 1-syscall-per-call transitions), and Preview 2 adds copy-heavy WIT IDL
  overhead with no batched completion rings, no live revocation, and no zero-zombie unloading.
- **`B8G-SI` replaces all of it with 5 orthogonal capability-gated Mode B ring verbs:**
  1. `B8G_SI_OP_CAS_READ` — read immutable content-addressed blobs by hash (replaces read-only files/paths).
  2. `B8G_SI_OP_STREAM_PUSH` / `B8G_SI_OP_STREAM_PULL` — zero-copy arena slice transfer (replaces stdio, pipes, sockets, rw buffers, display frames).
  3. `B8G_SI_OP_TIME_NOW` — monotonic time & deadline scheduling.
  4. `B8G_SI_OP_ENTROPY` — fill arena slice with random bytes.
  5. `B8G_SI_OP_RELEASE` — consumer release → zero-zombie RAM wipe & unload.
- **Role of WASI (`interface/core/wasi/`):** WASI is **strictly a legacy compatibility consumer**
  layered on top of `B8G-SI`. It owns zero I/O, clock, entropy, or lifecycle logic — it only
  projects integer FD numbers and POSIX `errno` codes onto `B8G-SI` so unmodified `.wasm` binaries
  keep running.

---

## 4. Native `<arch>-b8g` Targets vs. Independent Host Targets

In [`compiler/b8g-cc/b8g-cc.c`](compiler/b8g-cc/b8g-cc.c), **`<arch>-b8g`** is a first-class
freestanding target aligned directly to `kernel/` + `sysroot/b8g-c`:

| Target | LLVM Mapping | Flags Auto-Injected |
| :--- | :--- | :--- |
| `--target=b8g` / `x86_64-b8g` | `x86_64-unknown-none-elf` | `-ffreestanding -D__B8G__=1 -Ikernel -Isysroot/include` |
| `--target=aarch64-b8g` | `aarch64-unknown-none-elf` | `-ffreestanding -D__B8G__=1 -Ikernel -Isysroot/include` |
| `--target=riscv64-b8g` | `riscv64-unknown-none-elf` | `-ffreestanding -mcmodel=medany -D__B8G__=1 -Ikernel -Isysroot/include` |
| `--target=wasm32-b8g` | `wasm32-unknown-unknown` | `-ffreestanding -D__B8G__=1 -Ikernel -Isysroot/include` |
| `--target=<any-host-triple>` | passed through unchanged | Independent host/bridge target (or pure 1:1 upstream clang via `--legacy`) |

- `kernel/b8g-kernel.c`, `sysroot/b8g-si.c`, and `interface/core/wasi/wasi-host.c` are **100% architecture-independent**.
- Only `kernel/linker.ld` is RISC-V 64 / OpenSBI specific (`0x80200000`). Bare-metal `x86_64` / `aarch64` builds pair `b8g-kernel.c` with UEFI (`-Wl,/subsystem:efi_application`) or an arch-specific Limine linker script.

---

## 5. End-to-End Execution & Rolling Verification Flow

```
OCI 1.1 Store (blobs/sha512/ + oci-index.json + upstream commit + arena-checkpoint.v3)
      │
      ▼  Execution Policy Admissibility Gate: P_eff = P_caller ⊓ P_req  (sysroot/include/b8g-policy.h)
      │    B: boundary · D: display · L: lifetime · T: transport (no HTTP/B8G016)
      │    κ: caps + epoch + tenant · Λ: locality sovereignty · Ω: persona (0 overhead for consumer)
      ▼
External Guard (b8g_guard_vtable_t: constant-time gate + quaternion rollback + revoke chain)
      │
      ▼  Atomic b8g_kernel_materialize(&spec)   (declarative b8g_task_spec_t, pinned cap_handles)
      │
kernel/b8g-kernel.c ──► Mode B Batched Ring (b8g_kick) ──► sysroot/ B8G-SI (5 verbs) ──► interface/ (WASI, Node, V8)
```

Before rolling any upstream dependency (such as LLVM or `libv8`), `holo-compiler gate` enforces **3 ordered SHA-512 gates**:
1. **`app.b8g.gate.abi_hash`:** C-ABI record layouts (`-fdump-record-layouts`) — if unchanged, zero downstream consumers rebuild.
2. **`app.b8g.gate.ast_hash`:** Normalized semantic AST (`-ast-dump=json`, stripping source locs/ids) — skips comment/format-only commits.
3. **`app.b8g.gate.impl_hash`:** Compiled `-O2` object SHA-512 + runtime test verification.

### 5.1 Single Source of Truth: Volume vs. Runnable Container

AwesomeOs collapses Docker's separate Volume, Package, Image, and Container concepts into **one OCI 1.1 primitive**, distinguished strictly by whether a `b8g-policy` is attached:

| OCI 1.1 Artifact | Policy Attached? | Behavior |
| :--- | :--- | :--- |
| **B8G Volume (`.b8g`)** (`holo-build --volume <file>`) | **No** (`application/vnd.b8g.volume.v1`) | Single immutable, 64-byte-aligned `.b8g` layout across OCI, `mmap` `B8G_ARENA_V1`, bare-metal UEFI (`INIT.B8G`), and JS `SharedArrayBuffer` (`B8G_SI_OP_CAS_READ`). `holo-run` **fails closed** on passive Volumes. |
| **Runnable Container** (`holo-build <src.c\|.cpp\|.mts>`) | **Yes** (`app.b8g.policy.*` + `interface.v1+json`) | SHA-512 verified → `b8g-policy` gated → runnable via `holo-run`, `b8g_kernel_materialize()`, or auto-generated JS/TS class (`<module>.mts`). |
| **Warm Checkpoint** (`arena-checkpoint.v3`) | **Yes** (OCI Referrer) | Auto-snapshot / CoW diff over the immutable seed `.b8g` — instant RAM resume or $O(1)$ rollback on any node whose `b8g-policy` admits it. |

**Container & Btrfs Analogy:**
- **Seed `.b8g` Volume** $\approx$ Btrfs read-only seed subvolume / immutable OCI base layers (zero-copy `mmap`, `SharedArrayBuffer`, or bare-metal `\INIT.B8G`).
- **Runnable Container** $\approx$ Seed `.b8g` + `b8g-policy` admissibility guard + isolated `B8G_ARENA_V1` writable RAM arena.
- **Auto-Snapshot (`arena-checkpoint.v3`)** $\approx$ Btrfs self-deduplicating CoW diff over the seed `.b8g` — only mutated SHA-512 blobs or 64-byte arena deltas are stored, so cloning, migrating, or rolling back a container is an $O(1)$ digest swap with zero re-serialization.

### 5.2 Four-Pillar Mental Model & The Non-C `b8g-b8g` Era

| Pillar | Name | Role | Replaces |
| :--- | :--- | :--- | :--- |
| **Language** | **StealifyLang** (`.mts`) | Erasable typed TS with machine scalars (`i32`–`u64`, `f64`), `Policy`, and `wedge ^`. | C / C++ |
| **Compiler** | **StealifyCc** (`stealify-cc` / `b8g-cc` / `new B8gCc()`) | Native `StealifyLang → b8g-b8g` ISA compiler (zero C, zero LLVM), plus `b8g-c` bridge over LLVM 22 for today's x86/ARM/RISC-V/WASM silicon. | `clang` / `gcc` / `tsc` |
| **OCI Runtime** | **Holo / B8G** (`holo-build` · `holo-inspect` · `holo-run` · `b8g-ls` · `b8g-boot`) | Packs, verifies, inspects, lists (`bin`/`txt`/`exe`/`vol`), runs, and boots SHA-512 OCI 1.1 **Volumes** (`.b8g`) and **Containers**. | Docker + npm + `node-gyp` |
| **Architecture** | **B8G** (`b8g-b8g` · `b8g-abi` · `b8g-si` · `b8g-policy`) | Capability-native 32-bit ISA (`kernel/b8g-isa.h`), frozen ABI, 5 post-POSIX verbs, and admissibility policy. | POSIX + WASI + syscalls |

- **Native Non-C Path (`--target=b8g-b8g`):** `stealify-cc --target=b8g-b8g sysroot/policy.mts -o policy.b8g` lowers StealifyLang directly to 32-bit `b8g-b8g` machine instructions (including 1-cycle hardware `B8G_OP_GATE`), bypassing C and LLVM completely.
- **Silicon Bridge (`b8g-c`):** Today's x86_64/aarch64/riscv64/wasm32 hardware is bridged via `b8g-c` (C11) + LLVM 22 so every StealifyLang module runs at full native speed today while evolving cleanly into the non-C `b8g-b8g` era.

### 5.3 Universal `b8g-b8g` Mem-Containers (`application/vnd.b8g.isa.v1`) + Thin Host Stubs

Build **ONCE** for `--target=b8g-b8g` to produce a **156-byte** OCI 1.1 Mem-Container (`application/vnd.b8g.isa.v1`) with **0 C, 0 LLVM, and 0 DLL** — one architecture-independent SHA-512 artifact that scales across three execution tiers without recompiling:

| Tier | Execution Engine | Characteristics |
| :--- | :--- | :--- |
| **Tier-0 (Today)** | ~15 KB freestanding `b8g-cpu` thin host stub ([`kernel/b8g-cpu.c`](kernel/b8g-cpu.c), embedded in `holo-run`) | Runs any `application/vnd.b8g.isa.v1` Mem-Container directly on x86_64, aarch64, riscv64, or wasm32 with zero host SDKs or dynamic libraries. |
| **Tier-1** | Template JIT | Lowers `b8g-b8g` 32-bit machine words directly to host native registers on load (still 0 C, 0 LLVM). |
| **Tier-2** | Native `b8g-b8g` silicon | Executes the exact same OCI Mem-Container directly in hardware with 1-cycle `B8G_OP_GATE` capability checks. |

### 5.4 Aligned Boot Stack (`b8g-boot-*`) & Content-Typed Flat CAS (`b8g-ls`)

- **No separate `holo-ffi` or `holo-pm`:** Package management is simply the flat OCI 1.1 CAS (`holo-build --cas`, `b8g-ls`, `holo-run`), and **FFI is just a host-runtime bootloader** that boots a `.b8g` Volume inside Node.js or V8.
- **One internal `.b8g` format, five aligned `b8g-boot-*` editions (materialize only what you need):** If you use `b8g-boot-libcontainer` (`wslc` / Docker), you don't need `b8g-boot.exe` or `b8g-boot.efi` at all:
  - **Native Host (`b8g-boot`):** `b8g-boot <init.b8g>` — materialized as `b8g-boot.exe` only if needed on a host; runs `.b8g` directly on `b8g-cpu` / Tier-1 x86_64 JIT.
  - **Bare-Metal UEFI (`b8g-boot-uefi`):** `b8g-boot --uefi <init.b8g> --out=awesome-os.iso` — materializes `b8g-boot.efi` (`14.3 KB` PE32+, [`kernel/boot/uefi-boot.c`](kernel/boot/uefi-boot.c)) + `init.b8g` into an El Torito UEFI ISO (verified live on Hyper-V Gen 2).
  - **Legacy OCI / libcontainer (`b8g-boot-libcontainer`):** `b8g-boot --libcontainer <init.b8g> --out=awesome-os-wslc.tar` — materializes `b8g-boot.elf` (`12.4 KB` static ELF64, 4 raw Linux syscalls, [`kernel/boot/linux-boot.c`](kernel/boot/linux-boot.c)) + `init.b8g` into a `23.5 KB` `FROM scratch` OCI image (verified live on `wslc`).
  - **Node.js Bootloader (`b8g-boot-node`):** [`interface/core/b8g-kernel/nodejs/`](interface/core/b8g-kernel/nodejs/nodejs.md) (`b8g-abi.node`) + `holo-jit.dll` — boots `.b8g` Volumes & `COMPONENT_MODULE`s directly inside Node.js (zero `node-gyp`, zero separate FFI layer). *Inverse:* Node.js itself compiles for `--target=<arch>-b8g` as a composable `node.b8g` child `vol` materialized inside bare-metal B8G (`kernel/boot/b8g-boot.h`).
  - **V8 Isolate Bootloader (`b8g-boot-v8`):** `holo-build --target=v8` (`v8::CFunction` Fast-API) + [`interface/core/b8g-kernel/lo/node-abi/`](interface/core/b8g-kernel/lo/node-abi/node_abi_lo.c) — boots `.b8g` directly inside a V8 isolate with zero `api.js` / `gen.js` glue.
- **In-kernel bare-metal composition (`--embed=<name>:<child.b8g>`):** A root `.b8g` Volume can embed child `.b8g` Volumes (`kind = vol`, `3`), which [`kernel/boot/b8g-boot.h`](kernel/boot/b8g-boot.h) materializes directly inside `b8g-kernel` (`b8g_kernel_materialize` → run → zero-zombie `b8g_kernel_release`) on bare-metal UEFI, `wslc`, and native host identically.
- **Content-typed flat CAS (`bin` / `txt` / `exe` / `vol`):** `blobs/sha512/<sha512>` stays 100% flat and OCI 1.1 compliant (supporting default `dir`, `--cas=<store>` hardlink, and `--cas=<store> --store=flat` zero-copy drivers). Every blob is classified from its actual bytes — never from file extensions — into 4 fundamental kinds (`bin`, `txt`, `exe`, `vol`) stamped in OCI `app.b8g.kind` and `.b8g` entry metadata and displayed by `b8g-ls <oci-dir | file.b8g | cas-dir>`. Richer formats (JSON schemas, media) live in OCI `mediaType` / `annotations`.

---

## 6. Self-Hosting Bootstrap & Verification Commands

```powershell
# 1. Seed & bootstrap local OCI 1.1 CAS (7 deduplicated SHA-512 LLVM 22.1.8 blobs -> 22 hardlinked tools + audit-receipt.json)
cd compiler
clang -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror holo-compiler\holo-compiler.c -o holo-compiler-seed.exe
.\holo-compiler-seed.exe bootstrap
cd ..

# 2. Verify self-hosted OCI CAS & 3-gate hashes
.\compiler\out\oci\bin\holo-compiler.exe check --verify-cas
.\compiler\out\oci\bin\holo-compiler.exe gate kernel\b8g-kernel.c --freestanding

# 3. Cross-compile freestanding kernel for all 4 native <arch>-b8g targets
.\compiler\out\oci\bin\b8g-cc.exe --target=x86_64-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-x64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=aarch64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-arm64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=riscv64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-rv64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=wasm32-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-wasm.o

# 4. Run all C11 verification suites (zero warnings, -Werror)
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c kernel\b8g-kernel-test.c -o kernel\ktest.exe; .\kernel\ktest.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-si.c sysroot\b8g-c-test.c -o sysroot\ctest.exe; .\sysroot\ctest.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-policy-test.c -o sysroot\policy-test.exe; .\sysroot\policy-test.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinterface\core\wasi kernel\b8g-kernel.c sysroot\b8g-si.c interface\core\wasi\wasi-host.c interface\core\wasi\wasi-test.c -o interface\core\wasi\wtest.exe; .\interface\core\wasi\wtest.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c interface\core\b8g-kernel\example\demo-component.c interface\core\b8g-kernel\example\host-bridge.c -o interface\core\b8g-kernel\example\htest.exe; .\interface\core\b8g-kernel\example\htest.exe

# 5. Build ONCE, list content-typed CAS, and run/boot a universal b8g-b8g Mem-Container or .b8g Volume
.\compiler\out\oci\bin\holo-build.exe --target=b8g-b8g sysroot\policy.mts --module=b8g_policy --out=out\policy-b8g
.\compiler\out\oci\bin\b8g-ls.exe out\policy-b8g
.\compiler\out\oci\bin\holo-run.exe out\policy-b8g policyAllowsCaps 7 5

# 6. Aligned b8g-boot (materialize only the edition you need: host, UEFI ISO, or FROM-scratch libcontainer OCI tar)
.\compiler\out\oci\bin\b8g-boot.exe compiler\out\boot\init.b8g
.\compiler\out\oci\bin\b8g-boot.exe --uefi compiler\out\boot\init.b8g --out=compiler\out\boot\awesome-os.iso
.\compiler\out\oci\bin\b8g-boot.exe --libcontainer compiler\out\boot\init.b8g --out=compiler\out\boot\awesome-os-wslc.tar
```
