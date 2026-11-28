# B8G Kernel & ABI Architecture Explainer

> **Scope:** Clean minimal freestanding C11/C++11 core in [`kernel/`](README.md) (`b8g-abi.h`, `b8g-abi.hpp`, `b8g-kernel.h`, `b8g-kernel.c`) compiled directly with LLVM/Clang (`clang` + `lld`), and how [`interface/`](../interface/README.md) bridges connect to it.

## 1. Core Idea: Post-Neumann, RAM-Only Capability OS

Instead of a traditional OS stack with kernel/user privilege traps, stack-swapping context switches, and ambient global syscalls, AwesomeOs splits the core into **four small, decoupled pieces**:

```mermaid
flowchart LR
    COMP["Component (C/C++/Zig/WASM)\nexports 1 symbol: _register_<name>\nlinks against NOTHING"]
    BRIDGE["Host Bridge (interface/)\ninjects component_api_t\nmaps fast_fn -> kernel cap slot"]
    KERN["b8g-kernel.c (freestanding C11)\n64B b8g_task_arena_t + SQ/CQ rings\nround-robin capability dispatcher"]
    GUARD["External Guard (b8g_guard_vtable_t)\ncapability lattice + constant-time gate\nquaternion rollback + revoke chain"]

    COMP -- "LOAB descriptor" --> BRIDGE
    BRIDGE -- "grant(slot, handler, lock, mask)" --> KERN
    KERN -- "gate(lock, mask)?" --> GUARD
    GUARD -- "ALLOW / DENY / REVOKED" --> KERN
    KERN -- "on_unloaded / rollback" --> GUARD
```

## 2. Zero Ambient Authority (`b8g-abi.h` — Component ABI v2)

- A component **never** links against `libv8`, `libnode`, libc syscalls, or other components.
- It exports **one** symbol (`_register_<name>`) returning a 16-byte `'LOAB'` descriptor (`magic = 0x4C4F4142`, `version = 2`, `init_fn`).
- The host calls `init_fn(env, exports, api)` and hands it a `component_api_t` dispatch table. The component can only touch what is in that table.
- Every method can declare two paths:
  - **`fast_fn`:** raw C function pointer for direct register calls (~3–5 ns, no wrapper frames).
  - **`slow_fn`:** generic fallback for warmup, dynamic types, errors, or remote CapTP proxies.
- Capabilities cross boundaries as **table indices** (`component_cap_ref_t`), never raw pointers.

## 3. Append-Only Native Vtables (`B8gAbiHeader`)

- Every native vtable (such as `b8g_guard_vtable_t`) starts with the 32-byte `B8gAbiHeader` (`magic = B8G_VTABLE_MAGIC_V3 = 0x42384733`, `abi_version`, `struct_size`, `flags`, `schema_hash`, `build_id_lo`).
- **New functions** are strictly appended at the tail (`abi_version` increases, `struct_size` grows) — newer providers serve older consumers with zero flag-day rebuilds.
- **Data-layout changes** bump `schema_hash`, failing fast at bind time instead of silently corrupting memory.
- Consumers guard optional newer slots with `B8G_VTABLE_HAS_SLOT()`.

## 4. The Microkernel Is Just a Dispatcher (`b8g-kernel.c`)

- **No privilege traps, no stack context switches.** A task is a 64-byte `b8g_task_arena_t` (`B8G_ARENA_MAGIC_V3 = 0x33564742`) + a capability table + submission/completion rings of 64-byte `b8g_ring_entry_t`.
- A "syscall" is just a ring entry naming a `cap_handle` slot in *that task's* table.
- **The kernel enforces nothing itself** and **fails closed** without an injected guard:
  1. Before every dispatch, it calls `guard.gate(lock, mask)`.
  2. `B8G_GATE_ALLOW` → runs the handler and writes the completion.
  3. `B8G_GATE_DENY` → refuses this call, keeps the slot.
  4. `B8G_GATE_REVOKED` (or `notifyRevoked(lock)` from the outside revoke chain) → permanently drops the slot.
- **Zero-zombie lifecycle:** Tasks are consumer-counted (`retain` / `release`). When the last consumer releases, the kernel discards queued work, zeroes the task's RAM in place, bumps its generation, and notifies `guard.on_unloaded()`.
- **Declarative materialization:** Instead of imperative `spawn()`/`grant()` glue, tooling can emit one static `const b8g_task_spec_t` (with pinned or auto-assigned `cap_handle` slots) and call `kernel.materialize(&spec, out_slots)` atomically.

## 5. End-to-End Stack: OCI 1.1 CAS + `b8g-policy` + `sysroot/b8g-c` + `interface/`

```
OCI 1.1 Store (blobs/sha512/<hash> + oci-index.json + interface.v1+json + arena-checkpoint.v3)
      │
      ▼  Execution Policy Gate: P_eff = P_caller ⊓ P_req  (sysroot/include/b8g-policy.h)
      │    (B: boundary, D: display, L: lifetime, T: transport/no-HTTP, κ: caps+epoch, Λ: locality, Ω: persona)
      ▼
External Guard (b8g_guard_vtable_t: constant-time gate + quaternion rollback + revoke chain)
      │
      ▼  Atomic b8g_kernel_materialize(&spec)
kernel/b8g-kernel.c ──► Mode B Ring (b8g_kick) ──► sysroot/ B8G-SI (5 verbs) ──► interface/ (StealifyLang, Node, WASI)
```

- **One Sysroot (`sysroot/`):** `b8g-c` + 5-verb `B8G-SI` (`CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`) + 32-byte `b8g_policy_t` admissibility gate.
- **Universal `b8g-b8g` Volumes & Mem-Containers (Tier-0 / Tier-1 JIT):** `stealify-compile` / `b8g-compile --target=b8g-b8g` compiles StealifyLang modules such as [`sysroot/policy.mts`](../sysroot/policy.mts) directly into `.b8g` Volumes and Function-Granular OCI 1.1 Mem-Containers (`application/vnd.b8g.fn.v1`, 0 C, 0 LLVM, 0 DLL), executed on the Tier-1 x86_64 W^X JIT or freestanding [`b8g-cpu.c`](b8g-cpu.c) (scaling to Tier-2 native `b8g-b8g` silicon without recompiling).
- **Aligned Boot Stack (`kernel/boot/`):** Shared freestanding [`b8g-boot.h`](boot/b8g-boot.h) (`0` libc, live `B8G-SI` Mode B ring + nested `vol` materialization) powers bare-metal UEFI ([`uefi-boot.c`](boot/uefi-boot.c) → `b8g-boot.efi`) and `FROM scratch` Linux OCI ([`linux-boot.c`](boot/linux-boot.c) → `b8g-boot.elf`).
- **Unified Compiler & B8G CLI (`compiler/`):** Upstream LLVM 22 pinned by commit hash + `7/7` deduplicated SHA-512 multicall blobs in [`compiler/b8g-compile/oci-index.json`](../compiler/b8g-compile/oci-index.json) + raw `b8g-cc` + `b8g-compile` (`stealify-compile`, `b8g-ls`, `b8g-boot`) + [`holo-index.mts`](../compiler/b8g-compile/holo-index.mts).
- **Interfaces (`interface/`):** [`interface/stealify-lang/`](../interface/stealify-lang/README.md) (zero-Node `b8g\`...\`` + C++20 `cc\`...\`` + `constants.mts`), [`b8g-abi.node`](../interface/core/b8g-kernel/nodejs/nodejs.md), and WASI Preview 1 ([`interface/core/wasi/`](../interface/core/wasi/README.md)) map strictly **on top** of `sysroot/` + `kernel/`.
- **Working E2E Proofs (pure C11/C++20 + Node.js):**
  - [`kernel/b8g-kernel-test.c`](b8g-kernel-test.c) (10 suites) & [`kernel/b8g-cpu-test.c`](b8g-cpu-test.c) (`b8g-b8g` ISA emulator)
  - [`sysroot/b8g-c-test.c`](../sysroot/b8g-c-test.c) (5 native B8G-SI verbs)
  - [`sysroot/b8g-policy-test.c`](../sysroot/b8g-policy-test.c) (policy gate → `materialize` → ring)
  - [`interface/core/wasi/wasi-test.c`](../interface/core/wasi/wasi-test.c) (4 WASI-over-B8G-SI suites)
  - [`interface/core/b8g-kernel/example/host-bridge.c`](../interface/core/b8g-kernel/example/host-bridge.c) (C11 `COMPONENT_MODULE` vertical slice)
  - [`interface/stealify-lang/stealify-test.mts`](../interface/stealify-lang/stealify-test.mts) & [`docs/examples/js-consume-native.mts`](../docs/examples/js-consume-native.mts) (live JS/TS consumption via `b8g-abi.node`)
