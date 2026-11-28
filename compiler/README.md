# `compiler/` — Native C11 `b8g-cc` & `holo-compiler`

Pure native C11 compiler & OCI 1.1 CAS toolchain over upstream LLVM 22 (`clang` + `lld`) —
**zero PowerShell, zero Node, zero Zig, zero OpenSSL**.

```
compiler/
├── holo-compiler/
│   ├── holo-compiler.c              ← Native C11 CLI (built-in SHA-512): check, pack-oci, 3-gate verifier
│   ├── oci-index.json               ← Single source of truth: LLVM 22.1.8 commit + 7 SHA-512 multicall blobs
│   └── oci-b8g-manifest.schema.json ← Unified OCI 1.1 + 7-tuple + 3-gate + arena checkpoint schema
└── b8g-cc/
    └── b8g-cc.c                     ← Pure C11 compiler driver (auto-root, B8G presets, --legacy 1:1 passthrough)
```

## Self-Hosting Bootstrap (Auditable Local OCI CAS)
```powershell
# 1. Seed build once with host clang
clang -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror holo-compiler\holo-compiler.c -o holo-compiler-seed.exe

# 2. Bootstrap local OCI 1.1 CAS + hardlinked bin/ + self-hosted b8g-cc & holo-compiler + audit-receipt.json
.\holo-compiler-seed.exe bootstrap

# 3. From now on, run 100% from compiler\out\oci\bin\ (zero dependency on Program Files!)
.\out\oci\bin\holo-compiler.exe check --verify-cas
.\out\oci\bin\b8g-cc.exe --b8g-print-config
.\out\oci\bin\holo-compiler.exe gate ..\kernel\b8g-kernel.c --freestanding
```

## Native `<arch>-b8g` Freestanding Targets
`<arch>-b8g` is a first-class freestanding target in `b8g-cc` aligned directly to `kernel/` +
`sysroot/b8g-c` (auto-injects `-ffreestanding -D__B8G__=1 -Ikernel -Isysroot/include`, plus
`-mcmodel=medany` on `riscv64-b8g`). Every other `--target=<triple>` is driven independently.

```powershell
.\out\oci\bin\b8g-cc.exe --target=x86_64-b8g  -std=c11 -O2 -c ..\kernel\b8g-kernel.c -o k-x64.o
.\out\oci\bin\b8g-cc.exe --target=aarch64-b8g -std=c11 -O2 -c ..\kernel\b8g-kernel.c -o k-arm64.o
.\out\oci\bin\b8g-cc.exe --target=riscv64-b8g -std=c11 -O2 -c ..\kernel\b8g-kernel.c -o k-rv64.o
.\out\oci\bin\b8g-cc.exe --target=wasm32-b8g  -std=c11 -O2 -c ..\kernel\b8g-kernel.c -o k-wasm.o
```
