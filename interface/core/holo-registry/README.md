# holo-registry (`holo-index.mts`)

Zero-parse, `mmap`-ready $O(\log N)$ binary CAS index specification for massive multi-thousand-blob builds (such as **V8**, **Chromium**, and **LLVM**), where parsing multi-megabyte JSON `index.json` files on every compiler lookup is too slow.

## Single Source of Truth ([`holo-index.mts`](holo-index.mts))

Written in pure, zero-`#define`, zero-`#include` StealifyLang (`HoloHeader`, `entryOffset`, `poolBoundsOk`, `entryCompare`, `bsearchMid`):

```powershell
# Compile to Function-Granular OCI 1.1 CAS + Tier-1 x86_64 JIT
.\compiler\out\oci\bin\holo-build.exe --target=b8g-b8g --module=holo_index --out=out\holo-index interface\core\holo-registry\holo-index.mts

# Or materialize freestanding C11 B8G-SI object on demand
.\compiler\out\oci\bin\holo-build.exe --target=b8g-si --module=holo_index --out=out\holo-index-si interface\core\holo-registry\holo-index.mts
```
