# `compiler/` — Native C11 `b8g-cc` & `holo-compiler`

Pure native C11 compiler & OCI 1.1 CAS toolchain over upstream LLVM 22 (`clang` + `lld`) —
**zero PowerShell, zero Node, zero Zig, zero OpenSSL**.

```
compiler/
├── holo-compiler/
│   ├── holo-compiler.c              ← Native C11 multicall CLI: bootstrap, check, pack-oci, gate, build, inspect, run
│   ├── src/
│   │   ├── inspect-component.h      ← Zero-drift component recorder (interface.v1+json, --ts, runtime-agnostic --mts)
│   │   ├── oci-build.h              ← Native OCI 1.1 component builder (`holo-build`)
│   │   └── oci-run.h                ← SHA-512 verified + b8g-policy gated OCI runtime (`holo-run`)
│   ├── oci-index.json               ← Single source of truth: LLVM 22.1.8 commit + 7 SHA-512 multicall blobs
│   └── oci-b8g-manifest.schema.json ← Unified OCI 1.1 + interface.v1 + policy + 3-gate + arena schema
└── b8g-cc/
    └── b8g-cc.c                     ← Pure C11 compiler driver (auto-root, B8G presets, --legacy 1:1 passthrough)
```

## OCI 1.1 Builder, Introspector & Runtime (`holo-build` / `holo-inspect` / `holo-run`)
`holo-build.exe`, `holo-inspect.exe`, and `holo-run.exe` are 0-byte multicall hardlinks to `holo-compiler.exe` in `compiler/out/oci/bin/`:

```powershell
# Build a C11, StealifyLang C++20, or StealifyLang `.mts` source into a runnable OCI 1.1 Container (+ `<module>.mts` class)
.\out\oci\bin\holo-build.exe ..\sysroot\policy.mts --module=b8g_policy --out=..\sysroot\.awesome-oci\b8g-policy

# Pack any file into a passive, policy-less OCI 1.1 Volume (`holo-run` refuses execution)
.\out\oci\bin\holo-build.exe --volume ..\README.md --out=..\sysroot\.awesome-oci\readme-vol

# Inspect an OCI image without running it (or print its generated JS/TS class with --mts)
.\out\oci\bin\holo-inspect.exe ..\sysroot\.awesome-oci\b8g-policy
.\out\oci\bin\holo-inspect.exe ..\sysroot\.awesome-oci\b8g-policy --mts

# Verify SHA-512 + b8g-policy and execute a method directly
.\out\oci\bin\holo-run.exe ..\sysroot\.awesome-oci\b8g-policy policyAdmissible 15 5 3 2 2 1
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
