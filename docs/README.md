# AwesomeOs Documentation

Everything you need in **3 short chapters** (plus [`ARCHITECTURE.md`](../ARCHITECTURE.md) for the formal spec):

| Chapter | Audience | Covers |
| :--- | :--- | :--- |
| [**01 — Getting Started**](./01-getting-started.md) | Everyone (start here) | Why AwesomeOs exists, the 3 core cycles (Build/CAS, Zero-Zombie Lifecycle, Auto-Snapshot), and a 30-second `stealify-build` → `b8g-ls` → `b8g-boot` walkthrough. |
| [**02 — StealifyLang, JS/TS & Node/V8 Boot**](./02-stealify-and-js.md) | JS / TS & StealifyLang devs | Zero-LLVM ``b8g`...` `` (`b8g-jit.dll`), C++20 ``cc`...` ``, zero-`node-gyp` `b8g-boot-node` (`b8g-abi.node`), and `b8g-boot-v8` (`--target=v8`). |
| [**03 — Boot Editions & Raw Internals**](./03-boot-and-internals.md) | Systems engineers & LLM audits | All 6 `b8g-boot-*` editions (host, UEFI, `libcontainer`/`wslc`, Web, Node, V8), `kernel/boot/`, `sysroot/B8G-SI`, raw `b8g-cc` cross-compilation, and self-hosting bootstrap. |
| [**04 — Display Stack & Native Terminal**](./04-display-and-terminal.md) | Display, TUI & VMM devs | Universal 6-tier `b8g/display/sectium` meta-display (`vt100`..`vmm-virtio`), zero-JSX ``display`<b8g-*>` `` templates, zero-`terminfo` capability reflection, and `vt-bridge.mts` native `xterm` replacement. |
| [**Epic HyperScaler Roadmap**](./ROADMAP-HYPERSCALER.md) | Architecture & Milestones | Windows + Android HyperScaler (Omarchy, ARM Steam Borealis, AOS Android), multi-capset `virtio-gpu` (`gfxstream` + `Venus` + `B8G-GPU`), `b8g-vm-runner` `.wasm`, and `aos-vm` bridges. |

## Runnable Examples (`docs/examples/`)

- [`examples/js-meta-display.mts`](./examples/js-meta-display.mts) — ONE declarative `<b8g-surface>` template rendered across `vt100`, `ansi256` (procedural RGBA plasma), `kitty`, and `vmm-virtio` browser context.
- [`examples/js-b8g-print.mts`](./examples/js-b8g-print.mts) — Native `.b8g` container printing strings over `B8G_SI_OP_STREAM_PUSH` (`b8gPrint("...")`, zero libc) across UEFI, `wslc`, and WebAssembly.
- [`examples/js-stealify-calls.mts`](./examples/js-stealify-calls.mts) — StealifyLang intra-module cross-function calls (`B8G_OP_CALL` + hardware-checked `c[0]` spill stack + 2-pass forward fixup).
- [`examples/js-b8g-template.mts`](./examples/js-b8g-template.mts) — Zero-LLVM, zero-`node:*` in-process StealifyLang ``b8g`...` `` templates on `b8g-jit.dll` (Tier-1 x86_64 W^X JIT).
- [`examples/js-lifecycle-service.mts`](./examples/js-lifecycle-service.mts) — Zero-`@` StealifyLang container lifecycle (`init → readiness → handleRequest → preStop → dispose`) + `export const` lattice stamping.
- [`examples/verify-stealify-suite.mts`](./examples/verify-stealify-suite.mts) — End-to-end `Node.js ESM == Tier-1 JIT` parity verifier (`16/16` checks across `7` modules).
- [`examples/js-cc-template.mts`](./examples/js-cc-template.mts) — Inline C++20 native compilation via ``cc`...` `` with SHA-512 CAS caching.
- [`examples/js-consume-native.mts`](./examples/js-consume-native.mts) — Consuming a compiled native component in Node.js via `b8g-boot-node` (`b8g-abi.node`).
