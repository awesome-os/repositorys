# StealifyLang — Erasable TS Machine Layer & Zero-Bloat C++20 Subset

AwesomeOs's zero-bloat systems language surface, structured so every outer entry reads like a short book while focused building blocks live in `src/`.

## Module Surface

| File | Role | Key Exports / Surface |
| :--- | :--- | :--- |
| [`index.mts`](./index.mts) | Outer JS/TS entry over `b8g-boot-node` ([`b8g-abi.node`](../core/b8g-kernel/nodejs/nodejs.md)) — zero `tsc`, zero `node-gyp`, zero `node_modules` | ``cc`...` `` C++20 tagged template ([`src/cc-tag.mts`](./src/cc-tag.mts)), `loadComponent`, `loadStealifyDemo`, `loadB8gAbiAddon`, `B8G_DISPLAY`, `B8G_POLICY_OK` |
| [`src/b8g-tag.mts`](./src/b8g-tag.mts) | Zero-Node, zero-LLVM in-process StealifyLang ``b8g`...` `` tagged template compiler over `holo-jit.dll` (Tier-1 x86_64 W^X JIT) | ``b8g`...` ``, in-process SHA-512 CAS cache (`< 0.01 ms` hit) |
| [`types.mts`](./types.mts) | Zero-cost erasable machine scalar aliases (erased in JS/Node; lowered to exact widths by `stealify-compile` / `b8g-compile`) | `bool`, `i32`, `u32`, `i64`, `u64`, `f64` |
| [`constants.mts`](./constants.mts) | 70 canonical typed B8G constants across Component ABI v2, B8G-SI, and Execution Policy axes — **zero `#define`** | `COMPONENT_*`, `B8G_VTABLE_*`, `B8G_ARENA_*`, `B8G_STATUS_*`, `B8G_GATE_*`, `B8G_SI_*`, `B8G_BOUNDARY_*`, `B8G_DISPLAY_*`, `B8G_LIFETIME_*`, `B8G_TRANSPORT_*`, `B8G_LOCALITY_*`, `B8G_PERSONA_*`, `B8G_POLICY_*` |
| [`stealify.hpp`](./stealify.hpp) | Outer C++20 strict-subset header (`-std=c++20 -fno-exceptions -fno-rtti`, zero STL) | Joins [`src/policy.hpp`](./src/policy.hpp) (`stealify::Policy`, monotonic meet `&`), [`src/wedge.hpp`](./src/wedge.hpp) (`stealify::CapSet<N>`, compile-time `consteval operator^`), and [`src/bind.hpp`](./src/bind.hpp) (`STEALIFY_MODULE`, compile-time `mod.fn<Fn>()`) |
| [`templates/README.md`](./templates/README.md) | Zero-duplication index of canonical StealifyLang modules | `sysroot/policy.mts`, `compiler/b8g-compile/holo-index.mts`, `compiler/b8g-compile/holo-gate.mts`, `abi-negotiator.mts`, `quaternion-lock.mts` |

- **Reference component & live test:** [`src/stealify-demo.cpp`](./src/stealify-demo.cpp) and [`stealify-test.mts`](./stealify-test.mts).

## Build & Run

```powershell
$cc   = "E:\awesome-os-repositorys\compiler\out\oci\bin\b8g-cc.exe"
$incK = "-IE:\awesome-os-repositorys\kernel"
$incS = "-IE:\awesome-os-repositorys\sysroot\include"

# 1. Build native b8g-abi.node addon (zero node-gyp)
& $cc --b8g-component -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror $incK `
  interface\core\b8g-kernel\nodejs\b8g-abi-node.c `
  -o interface\core\b8g-kernel\nodejs\b8g-abi.node

# 2. Build StealifyLang C++20 component & auto-emit runtime-agnostic .mts in one command
& $cc --b8g-c++ --b8g-component -std=c++20 -fno-exceptions -fno-rtti -O2 `
  -Wall -Wextra -Wpedantic -Werror $incK $incS `
  --b8g-module=stealify_demo `
  --b8g-emit-mts=interface\stealify-lang\.awesome-oci\stealify_demo.gen.mts `
  interface\stealify-lang\src\stealify-demo.cpp `
  -o interface\stealify-lang\stealify-demo.dll

# 3. Run erasable TypeScript facade directly in Node.js
node interface\stealify-lang\stealify-test.mts
```
