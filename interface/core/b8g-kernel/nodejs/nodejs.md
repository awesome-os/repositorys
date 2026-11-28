# `b8g-abi.node` — Node.js Host Adapter

Zero-dependency Node-API v8 bridge between Node.js and the B8G Component ABI v2 (`b8g-abi.h`).

- **Entry:** [`b8g-abi-node.c`](./b8g-abi-node.c) → joins [`src/platform-dl.h`](./src/platform-dl.h), [`src/napi-symbols.h`](./src/napi-symbols.h), [`src/component-bridge.h`](./src/component-bridge.h).
- **Exports:** `abiVersion` (`2`) · `loadComponent<T>(libraryPath, moduleName): T`.
- **Host Hook:** [`register.mts`](./register.mts) wires `b8g-abi.node` into `globalThis.__b8g_load` for runtime-agnostic `.mts` modules.
- **Tutorial:** See [`docs/HOW-TO-BUILD-NODE-ADDONS.md`](../../../../docs/HOW-TO-BUILD-NODE-ADDONS.md).
