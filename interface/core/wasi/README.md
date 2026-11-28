# Legacy WASI Compatibility Adapter (`interface/core/wasi`)

> **Architectural Position:** [`B8G-SI`](../../../sysroot/include/b8g-si.h) is the canonical
> post-POSIX successor to WASI. This folder provides two thin WASI Preview 1 adapters:
> - [`b8g-wasi.mts`](./b8g-wasi.mts) — Runtime-independent, zero-`node:*` **Wasmer replacement** (`runWasi()` over standard `WebAssembly.instantiate`, portable across Browser, Node.js, Deno, Bun, Workers, and `b8g-es`).
> - [`wasi-host.c`](./wasi-host.c) — Freestanding C11 WASI-over-`B8G-SI` host adapter for `b8g-kernel`.

```powershell
# Build & test via b8g-cc (or clang -I../../../kernel -I../../../sysroot/include -I.)
clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I../../../kernel -I../../../sysroot/include -I. `
  ../../../kernel/b8g-kernel.c ../../../sysroot/b8g-si.c wasi-host.c wasi-test.c -o wasi-test.exe
.\wasi-test.exe
```
