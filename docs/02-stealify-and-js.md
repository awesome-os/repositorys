# 02 — StealifyLang, JS/TS & Node/V8 Boot (`b8g-boot-node` · `b8g-boot-v8`)

Write and run native B8G code directly from JavaScript / TypeScript with **zero `node-gyp`,
zero `node_modules`, zero `tsc`, and zero hand-written `.d.ts` files**.

---

## 1. Zero-LLVM Start: Inline StealifyLang with ``b8g`...` ``

Compile and run StealifyLang inline on the in-process Tier-1 x86_64 W^X JIT (`b8g-jit.dll`) —
**zero `node:*` imports, zero C, zero LLVM, `< 0.01 ms` cache hit**:

```ts
import { b8g } from '../../interface/stealify-lang/src/b8g-tag.mts';

const addScaled = b8g`
  export function addScaled(a: u64, b: u64): u64 {
    return (a + b) * 2;
  }
`;
addScaled(10, 11); // => 42
```

Run directly in Node.js (22+ / 26+):
```powershell
node docs\examples\js-b8g-template.mts
```

---

## 2. StealifyLang Surface (`interface/stealify-lang/`)

| File | Role |
| :--- | :--- |
| [`types.mts`](../interface/stealify-lang/types.mts) | Erasable machine scalar aliases (`bool`, `i32`, `u32`, `i64`, `u64`, `f64`) — erased in Node.js, lowered to exact widths by `stealify-build` / `b8g-build`. |
| [`constants.mts`](../interface/stealify-lang/constants.mts) | 70 canonical typed B8G constants (`COMPONENT_*`, `B8G_VTABLE_*`, `B8G_SI_*`, `B8G_LATTICE_*`) — zero `#define`. |
| [`src/b8g-tag.mts`](../interface/stealify-lang/src/b8g-tag.mts) | Zero-Node ``b8g`...` `` tagged template compiler over `b8g-jit.dll`. |
| [`index.mts`](../interface/stealify-lang/index.mts) | Outer JS/TS entry with C++20 ``cc`...` `` tagged template (`src/cc-tag.mts`, SHA-512 CAS cached). |
| [`stealify.hpp`](../interface/stealify-lang/stealify.hpp) | Zero-STL C++20 strict-subset header (`-fno-exceptions -fno-rtti`, `stealify::Policy`, `operator^`, `STEALIFY_MODULE`). |
| [`templates/README.md`](../interface/stealify-lang/templates/README.md) | Index of canonical zero-duplication StealifyLang modules (`lattice.mts`, `b8g-index.mts`, `b8g-gate.mts`, etc.). |

Verify `Node.js ESM == Tier-1 JIT` parity across all canonical modules:
```powershell
node docs\examples\verify-stealify-suite.mts
```

---

## 3. Inline Native C++20 with ``cc`...` ``

When you need inline C11/C++20 compiled once per unique source and cached by SHA-512 in CAS:

```ts
import { cc } from '../../interface/stealify-lang/index.mts';
const makeScaler = (factor: number) => cc<(x: number) => number>`
  int64_t scale(int64_t x) { return x * ${factor}; }
`;
makeScaler(3)(14); // => 42
```

See [`docs/examples/js-cc-template.mts`](./examples/js-cc-template.mts).

---

## 4. `b8g-boot-node` (Zero-`node-gyp` Node Addons) & `b8g-boot-v8`

There is no separate `holo-ffi` layer — Node.js and V8 simply boot `.b8g` / `COMPONENT_MODULE`
binaries via thin host bootloaders:

### Build `b8g-abi.node` Once (Zero `node-gyp`, Zero `node.lib`)
```powershell
$cc = "E:\awesome-os-repositorys\compiler\out\oci\bin\b8g-cc.exe"

& $cc --b8g-component -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror `
  interface\core\b8g-kernel\nodejs\b8g-abi-node.c `
  -o interface\core\b8g-kernel\nodejs\b8g-abi.node
```

### Compile a C++20 Component & Consume Directly in Node.js
```powershell
$bin = "E:\awesome-os-repositorys\compiler\out\oci\bin"

& "$bin\b8g-build.exe" interface\stealify-lang\src\stealify-demo.cpp `
  --module=stealify_demo `
  --out=interface\stealify-lang\.awesome-oci\stealify-demo
```

```ts
import { registerB8gNodeHost } from '../../interface/core/b8g-kernel/nodejs/register.mts';

registerB8gNodeHost({
  libraries: { stealify_demo: 'interface/stealify-lang/stealify-demo.dll' },
});

const { StealifyDemo, add, greet } = await import(
  '../../interface/stealify-lang/.awesome-oci/stealify-demo/stealify_demo.mts'
);
console.log(new StealifyDemo().add(40, 2), add(20, 22), greet('nodejs'));
```

See [`docs/examples/js-consume-native.mts`](./examples/js-consume-native.mts) and
[`interface/core/b8g-kernel/nodejs/nodejs.md`](../interface/core/b8g-kernel/nodejs/nodejs.md).

### Direct V8 Fast-API Boot (`b8g-boot-v8`)
```powershell
& "$bin\b8g-build.exe" --target=v8 sysroot\lattice.mts --module=b8g_lattice --out=out\v8-lattice
```
Emits direct `v8::CFunction` bindings (`_register_b8g_lattice`) with zero `api.js` / `gen.js` glue.

> **Node-like DX & Zero-Wasmer WASI (Zero `node:*` imports):**
> - [`interface/core/b8g-kernel/nodejs/node-b8g.mts`](../interface/core/b8g-kernel/nodejs/node-b8g.mts) — Executable StealifyLang manifest & zero-Node runtime (`createNodeB8g(volBytes)` exposing familiar `fs.readFileSync`, `crypto.randomBytes`, `process.stdout.write` directly over `.b8g` + `B8G-SI`, stripping `deps/v8` & `deps/uv`).
> - [`interface/core/wasi/b8g-wasi.mts`](../interface/core/wasi/b8g-wasi.mts) — Zero-Wasmer WASI Preview 1 host (`runWasi()` + `mountB8gVolume()` mounting `.b8g` as `/` for unmodified `.wasm` binaries).

Next: **[Chapter 03 — Boot Editions & Raw Internals →](./03-boot-and-internals.md)**
