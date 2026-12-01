---
name: stealifylang
description: >-
  Authoritative guide for writing, compiling, stamping, and verifying clean StealifyLang
  (.mts) modules in e:\awesome-os-repositorys that run directly in Node.js ESM and compile
  straight to bare-metal b8g-b8g .b8g Volumes (zero C, zero LLVM, zero @-decorators). Use
  whenever authoring or porting sysroot, kernel-adjacent, compiler adapter, or container
  modules to StealifyLang.
---

# StealifyLang — Clean Bare-Metal `.mts` Language & Compiler Skill

> **Single Source of Truth (Author in StealifyLang → Reversible C Materialization):** In `e:\awesome-os-repositorys`, **author everything first in pure StealifyLang (`.mts`)** using declarative tables and **template string literals** (``b8g`...` ``, ``cc`...` ``, and deterministic C emitters like `stamp-bootstrap-c.mts`) to minimize code volume and audit surface. Pure `.mts` compiles straight to bare-metal `b8g-b8g` (`.b8g`, `0` C, `0` LLVM) with 100% `Node.js ESM == Tier-1 JIT` parity, and **materializes legacy C `.h`/`.c` files reversibly** with SHA-512 provenance whenever legacy C/OS toolchains need them (e.g. `bootstrap-c/include/*.h` or thin `WinHvPlatform.dll` / `/dev/kvm` / Vulkan shims). Never hand-maintain duplicate C when it can be stamped or emitted from a compact `.mts` template literal.

---

## 1. Core Language Rules (What Compiles to Bare-Metal `.b8g`)

1. **Machine Scalars (`interface/stealify-lang/types.mts`):**
   Always import exact machine widths with `import type` so Node.js erases them cleanly while `stealify-build` lowers them to exact register widths:
   ```ts
   import type { bool, i32, u32, i64, u64, f64 } from '../../interface/stealify-lang/types.mts';
   ```
2. **Typed Constants Only (`interface/stealify-lang/constants.mts`):**
   Import canonical constants (`B8G_LATTICE_*`, `B8G_SI_*`, `B8G_OP_*`, `B8G_DISPLAY_*`, etc.) from `constants.mts` — zero `#define`, zero magic literals. AST tree-shaking automatically drops unused constants.
3. **Zero `@` Decorators, Zero Classes, Zero `node:*`:**
   - Never use `@decorator` syntax, classes, `try/catch`, dynamic closures, or `node:*` imports inside bare-metal `.mts` modules.
   - Any host-side Node.js tooling (e.g. stampers, extractors) MUST route all `node:*` imports exclusively through `interface/stealify-lang/host-node.mts`.
4. **Pure Functions & Cross-Function Calls (`B8G_OP_CALL` / `B8G_OP_RET`):**
   - Intra-module calls (including forward references and nested calls) compile with 2-pass PC fixup and caller-save spill frames on the `c[0]` task arena (see [`docs/examples/js-stealify-calls.mts`](../../../docs/examples/js-stealify-calls.mts)).
   - Pack multi-byte encodings into `u32` / `u64` words with bitwise ops so Node.js and `b8g-b8g` produce bit-identical results (see `compiler/adapters/x64-adapter.mts`).
5. **Constant-Time Capability Checks:**
   Write capability gates as `((callerMask & reqMask) ^ reqMask) === 0` (or `b8gGate(callerMask, reqMask)`), which lowers to 1-cycle `B8G_OP_GATE`.

---

## 2. Zero-`@` Container Lifecycle & `b8g-lattice` Stamping

Every runnable `.b8g` container declares its 7-axis lattice traits as plain `export const` values and its lifecycle as plain `export function` hooks (see [`docs/examples/js-lifecycle-service.mts`](../../../docs/examples/js-lifecycle-service.mts) & [`docs/examples/js-b8g-print.mts`](../../../docs/examples/js-b8g-print.mts)):

```ts
export const CONTAINER_LIFETIME: u32 = B8G_LIFETIME_WARM_RAM;
export const CONTAINER_LOCALITY: u32 = B8G_LOCALITY_LOCAL_RAM;
export const CONTAINER_DISPLAY: u32  = B8G_DISPLAY_HEADLESS;
export const CONTAINER_PERSONA: u32  = B8G_PERSONA_CONSUMER;

export function init(): u32 { return 1; }
export function readiness(caps: u64): u32 { return ((caps & B8G_SI_CAP_STREAM_PUSH) ^ B8G_SI_CAP_STREAM_PUSH) === 0 ? 1 : 0; }
export function main(caps: u64): u64 {
  b8gPrint("[stealify] hello bare-metal\n");
  return 42;
}
export function preStop(): u32 { return 0; }
export function dispose(): u32 { return 0; }
```

`b8g-boot` / `b8g-run` enforces the exact sequence `SHA-512 verify → b8g-lattice gate → init → readiness(caps) → main(caps) → preStop → dispose → RAM wipe (0 zombies)` identically on native host, UEFI ISO, `wslc` OCI, and `b8g-boot.wasm`.

---

## 3. Hardware ISA Intrinsics & `b8gPrint`

Defined in [`interface/stealify-lang/types.mts`](../../../interface/stealify-lang/types.mts):
- **`b8gGate(callerMask, reqMask)`** → `B8G_OP_GATE` (1-cycle capability admissibility)
- **`b8gKick(maxOps)`** → `B8G_OP_KICK` (Mode-B ring submission kick)
- **`b8gLoad(capReg, off)` / `b8gStore(capReg, off, val)` / `b8gWipe(capReg)`** → bounds- & tag-checked capability memory ops (`B8G_OP_CLD`/`CST`/`CWIPE`)
- **`b8gAsm(op, rd, ra, rb, imm14)`** → raw 32-bit `b8g-b8g` instruction word
- **`b8gPrint("...")`** → Mode-B `B8G_SI_OP_STREAM_PUSH` over `c[0]` task arena (VT100/GOP console output with zero libc)

---

## 4. Already-Rewritten Canonical StealifyLang Modules (Study Before Porting)

| Module | What It Replaces | Role |
| :--- | :--- | :--- |
| [`sysroot/lattice.mts`](../../../sysroot/lattice.mts) | Hand-written C/C++ policy checks | 7-axis `latticeMeetMask`, `latticeAllowsCaps`, `latticeAdmissible` |
| [`compiler/b8g-build/b8g-index.mts`](../../../compiler/b8g-build/b8g-index.mts) | C binary volume index math | `.b8g` header validation, offset/bounds, binary search |
| [`compiler/b8g-build/b8g-gate.mts`](../../../compiler/b8g-build/b8g-gate.mts) | C artifact gating logic | `classifyArtifact`, `gateRebuildPlan`, `guardVerdict` |
| [`compiler/adapters/{x64,arm64,rv64,wasm32}-adapter.mts`](../../../compiler/adapters/x64-adapter.mts) | C instruction encoders | Self-hosted `b8g-b8g` → `x64`/`arm64`/`rv64`/`wasm32` encoders |
| [`interface/stealify-lang/templates/abi-negotiator.mts`](../../../interface/stealify-lang/templates/abi-negotiator.mts) | Duplicated C ABI checks | `vtableCompatible`, `descriptorCompatible` |
| [`interface/stealify-lang/templates/quaternion-lock.mts`](../../../interface/stealify-lang/templates/quaternion-lock.mts) | C quaternion rollback math | `quatNormSq`, `quatMulW`, `quatIsUnit` |

### Stamping Freestanding C11 Headers (`bootstrap-c/`)
Whenever you change `interface/stealify-lang/{abi-schema,constants,display-tables}.mts` or the lattice axis tables, **never hand-edit `bootstrap-c/include/*.h`** — re-stamp deterministically:
```powershell
node interface\stealify-lang\stamp-bootstrap-c.mts          # stamp all bootstrap-c headers
node interface\stealify-lang\stamp-bootstrap-c.mts --check  # verify zero drift
```

---

## 5. Inline Templates & Build/Verify Commands

- **Zero-LLVM inline JIT:** ``import { b8g } from '../../interface/stealify-lang/src/b8g-tag.mts';`` (runs on `b8g-jit.dll`, zero `node:*`).
- **Inline C++20 (SHA-512 CAS cached):** ``import { cc } from '../../interface/stealify-lang/index.mts';``

```powershell
$bin = '.\compiler\out\oci\bin'

# 1. Compile .mts directly to a bare-metal .b8g Volume (0 C, 0 LLVM)
& "$bin\stealify-build.exe" .\sysroot\lattice.mts .\compiler\out\boot\lattice.b8g
& "$bin\b8g-ls.exe" .\compiler\out\boot\lattice.b8g

# 2. Verify 100% Node.js ESM == Tier-1 JIT parity across all canonical modules
node docs\examples\verify-stealify-suite.mts

# 3. Verify zero bootstrap-c header drift
node interface\stealify-lang\stamp-bootstrap-c.mts --check
```
