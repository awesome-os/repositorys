# Legacy WASI Compatibility Adapter (`interface/core/wasi`)

> **Architectural Position:** [`B8G-SI`](../../../sysroot/include/b8g-si.h) is the canonical
> post-POSIX successor to WASI. This module is **strictly a legacy consumer of `B8G-SI`** that
> exposes WASI Preview 1 (integer FD table + `errno` translation) so unmodified `.wasm` binaries
> keep running. Zero I/O, clock, entropy, or release logic lives here.

```powershell
# Build & test via b8g-cc (or clang -I../../../kernel -I../../../sysroot/include -I.)
clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I../../../kernel -I../../../sysroot/include -I. `
  ../../../kernel/b8g-kernel.c ../../../sysroot/b8g-si.c wasi-host.c wasi-test.c -o wasi-test.exe
.\wasi-test.exe
```
