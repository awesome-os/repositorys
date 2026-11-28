# AwesomeOs Documentation

Welcome to the AwesomeOs guides and runnable examples.

| Guide | Audience | What You'll Learn |
| :--- | :--- | :--- |
| [**JS & TypeScript Quickstart**](./JS-TS-QUICKSTART.md) | JS / TS developers | Build a native component into a self-describing OCI 1.1 image, inspect its API, generate a **runtime-agnostic `.mts`** module, and `import { add, greet }` directly — zero `node-gyp`, zero `node_modules`, zero `tsc`. |
| [**How to Build Node Addons**](./HOW-TO-BUILD-NODE-ADDONS.md) | Node.js developers | One-command `b8g-cc --b8g-emit-mts` workflow to build `b8g-abi.node` and native components without `node-gyp`. |
| [**System Architecture**](../ARCHITECTURE.md) | Systems & kernel engineers | The 4-unit DAG (`kernel/` → `sysroot/` → `interface/`, `compiler/`), `B8G-SI`, `b8g-policy`, `<arch>-b8g` targets, and OCI 1.1 CAS. |
| [**StealifyLang**](../interface/stealify-lang/README.md) | Polyglot / C++20 & TS authors | Header-only C++20 strict subset (`stealify::Policy`, compile-time `wedge ^`) + TypeScript facade. |
| [**Native `b8g-abi.node` Bridge**](../interface/core/b8g-kernel/nodejs/nodejs.md) | Node.js integrators | Zero-dependency Node-API v8 bridge for Component ABI v2. |

## Runnable Examples

- [`examples/js-consume-native.mts`](./examples/js-consume-native.mts) — Registers the Node.js B8G host and imports a runtime-agnostic `.mts` generated directly from native C++20 code.
