# AwesomeOs Documentation

Welcome to the AwesomeOs guides and runnable examples.

| Pillar | Name | Role |
| :--- | :--- | :--- |
| **Language** | **StealifyLang** (`.mts`) | Erasable typed TS with machine scalars (`i32`–`u64`, `f64`), `Policy`, and `wedge ^` (replaces C/C++). |
| **Compiler** | **StealifyCompile** (`stealify-compile` / raw `b8g-cc`) | Compiles StealifyLang directly to native **`.b8g`** (zero C, zero LLVM); raw `b8g-cc` bridges C11/C++20 to `<arch>-b8g`. |
| **OCI & B8G CLI** | **Holo / B8G** (`holo-build` · `holo-inspect` · `holo-run` · `b8g-ls` · `b8g-boot`) | SHA-512 OCI 1.1 **Volumes** (`.b8g`, content-typed `bin`/`txt`/`exe`/`vol`), **Containers** (`b8g-policy`), and aligned `b8g-boot-*` editions (host / `--uefi` / `--libcontainer`). |
| **Architecture** | **B8G** (`b8g-b8g` · `b8g-abi` · `b8g-si` · `b8g-policy`) | Capability-native 32-bit ISA, frozen ABI, 5 post-POSIX verbs, and admissibility gate. |

## Guides

| Guide | Audience | What You'll Learn |
| :--- | :--- | :--- |
| [**Lifecycle & Boot Guide**](./LIFECYCLE-AND-BOOT-GUIDE.md) | Everyone (start here) | Why every piece exists (`.b8g`, `bin`/`txt`/`exe`/`vol` CAS, no `holo-ffi`/`holo-pm`), the 3 core cycles (Build/CAS, Zero-Zombie Lifecycle, Btrfs-style Auto-Snapshot), and how one `init.b8g` boots on host, bare-metal UEFI, `wslc`/Docker, Node.js, and V8. |
| [**JS & TypeScript Quickstart**](./JS-TS-QUICKSTART.md) | JS / TS developers | Start in 5 seconds with inline native ``cc`...` `` tagged templates (`import { cc } from 'stealify-lang'`, SHA-512 CAS cached), compile a **156-byte `b8g-b8g` Mem-Container** (0 C, 0 LLVM, 0 DLL), or build a self-describing OCI 1.1 image and consume its idiomatic JS/TS class (`new StealifyDemo()`) — zero `node-gyp`, zero `node_modules`, zero `tsc`. |
| [**How to Build Node Addons**](./HOW-TO-BUILD-NODE-ADDONS.md) | Node.js developers | One-command `b8g-cc --b8g-emit-mts` workflow to build `b8g-abi.node` and native components without `node-gyp`. |
| [**System Architecture**](../ARCHITECTURE.md) | Systems & kernel engineers | The 4-unit DAG (`kernel/` → `sysroot/` → `interface/`, `compiler/`), `B8G-SI`, `b8g-policy`, `<arch>-b8g` targets, and OCI 1.1 CAS. |
| [**StealifyLang**](../interface/stealify-lang/README.md) | Polyglot / C++20 & TS authors | Erasable TS machine scalars (`types.mts`), 70 typed B8G constants (`constants.mts`), ``cc`...` `` compiler (`index.mts`), C++20 strict subset (`stealify.hpp`), and 5 canonical modules (`templates/README.md`). |
| [**Native `b8g-abi.node` Bridge**](../interface/core/b8g-kernel/nodejs/nodejs.md) | Node.js integrators | Zero-dependency Node-API v8 bridge for Component ABI v2. |

## Runnable Examples

- [`examples/js-b8g-template.mts`](./examples/js-b8g-template.mts) — Zero-LLVM, zero-`node:*` in-process StealifyLang ``b8g`...` `` templates on `holo-jit.dll` (Tier-1 x86_64 W^X JIT, `< 0.01 ms` cache hit).
- [`examples/js-lifecycle-service.mts`](./examples/js-lifecycle-service.mts) — Zero-`@` StealifyLang container lifecycle (`init → readiness → <method> → preStop → dispose`) + `export const` OCI policy stamping.
- [`examples/verify-stealify-suite.mts`](./examples/verify-stealify-suite.mts) — End-to-end `Node.js ESM == holo-build/holo-run Tier-1 JIT` parity verifier across all core StealifyLang modules.
- [`examples/js-cc-template.mts`](./examples/js-cc-template.mts) — Inline C++20 native compilation via `import { cc } from 'stealify-lang'` tagged templates with SHA-512 CAS caching.
- [`examples/js-consume-native.mts`](./examples/js-consume-native.mts) — Registers the Node.js B8G host and imports a runtime-agnostic `.mts` generated directly from native C++20 code.
