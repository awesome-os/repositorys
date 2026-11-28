# AwesomeOs Documentation

Welcome to the AwesomeOs guides and runnable examples.

| Pillar | Name | Role |
| :--- | :--- | :--- |
| **Language** | **StealifyLang** (`.mts`) | Erasable typed TS with machine scalars (`i32`–`u64`, `f64`), `Policy`, and `wedge ^` (replaces C/C++). |
| **Compiler** | **StealifyCc** (`stealify-cc` / `b8g-cc`) | Compiles directly to native **`b8g-b8g`** ISA (zero C, zero LLVM), with `b8g-c` as the silicon bridge for x86/ARM/RISC-V/WASM. |
| **OCI Runtime** | **Holo** (`holo-build` · `holo-inspect` · `holo-run`) | SHA-512 OCI 1.1 **Volumes** (no policy) and **Containers** (with `b8g-policy` + JS/TS class). |
| **Architecture** | **B8G** (`b8g-b8g` · `b8g-abi` · `b8g-si` · `b8g-policy`) | Capability-native 32-bit ISA, frozen ABI, 5 post-POSIX verbs, and admissibility gate. |

## Guides

| Guide | Audience | What You'll Learn |
| :--- | :--- | :--- |
| [**JS & TypeScript Quickstart**](./JS-TS-QUICKSTART.md) | JS / TS developers | Start in 5 seconds with inline native ``cc`...` `` tagged templates (`import { cc } from 'stealify-lang'`, SHA-512 CAS cached), or build a native component into a self-describing OCI 1.1 image, inspect its API, generate a **runtime-agnostic `.mts`** module, and `import { add, greet }` directly — zero `node-gyp`, zero `node_modules`, zero `tsc`. |
| [**How to Build Node Addons**](./HOW-TO-BUILD-NODE-ADDONS.md) | Node.js developers | One-command `b8g-cc --b8g-emit-mts` workflow to build `b8g-abi.node` and native components without `node-gyp`. |
| [**System Architecture**](../ARCHITECTURE.md) | Systems & kernel engineers | The 4-unit DAG (`kernel/` → `sysroot/` → `interface/`, `compiler/`), `B8G-SI`, `b8g-policy`, `<arch>-b8g` targets, and OCI 1.1 CAS. |
| [**StealifyLang**](../interface/stealify-lang/README.md) | Polyglot / C++20 & TS authors | Header-only C++20 strict subset (`stealify::Policy`, compile-time `wedge ^`) + TypeScript facade. |
| [**Native `b8g-abi.node` Bridge**](../interface/core/b8g-kernel/nodejs/nodejs.md) | Node.js integrators | Zero-dependency Node-API v8 bridge for Component ABI v2. |

## Runnable Examples

- [`examples/js-cc-template.mts`](./examples/js-cc-template.mts) — Inline native compilation via `import { cc } from 'stealify-lang'` tagged templates with SHA-512 CAS caching.
- [`examples/js-consume-native.mts`](./examples/js-consume-native.mts) — Registers the Node.js B8G host and imports a runtime-agnostic `.mts` generated directly from native C++20 code.
