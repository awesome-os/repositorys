# `compiler/` — AwesomeOs Native C11 `b8g-cc` & `holo-compiler`

Pure native C11 compiler & OCI 1.1 CAS toolchain over upstream LLVM 22 (`clang` + `lld`) —
**zero PowerShell, zero Node, zero Zig, zero OpenSSL**.

```
compiler/
├── src/
│   └── host-util.h                  ← Shared host utilities (fs, path, process, hardlink helpers)
├── holo-compiler/
│   ├── holo-compiler.c              ← 134-line outer multicall entry: bootstrap, check, pack-oci, gate, build, inspect, run
│   ├── holo-gate.mts                ← StealifyLang 3-gate validator module
│   ├── src/
│   │   ├── sha512.h                 ← Zero-dep FIPS-180-4 SHA-512 implementation
│   │   ├── oci-index.h              ← OCI 1.1 index & CAS blob reader/writer
│   │   ├── oci-gate.h               ← 3-gate (ABI / AST / impl SHA-512) verifier
│   │   ├── inspect-component.h      ← Zero-drift component recorder (interface.v1+json, --ts, runtime-agnostic --mts)
│   │   ├── stealify-to-c11.h        ← Stage-1 StealifyLang `.mts` → C11 transpiler
│   │   ├── stealify-to-b8g.h        ← Stage-1 StealifyLang `.mts` → native `b8g-b8g` ISA emitter (0 C, 0 LLVM)
│   │   ├── oci-build.h              ← Native OCI 1.1 Container & `b8g-b8g` Mem-Container builder (`holo-build`)
│   │   └── oci-run.h                ← SHA-512 verified + b8g-policy gated OCI & Mem-Container runtime (`holo-run`)
│   ├── oci-index.json               ← Single source of truth: LLVM 22.1.8 commit + 7 SHA-512 multicall blobs
│   └── oci-b8g-manifest.schema.json ← Unified OCI 1.1 + interface.v1 + policy + 3-gate + arena + `b8g.isa.v1` schema
└── b8g-cc/
    ├── b8g-cc.c                     ← Pure C11 compiler driver (auto-root, B8G presets, --legacy 1:1 passthrough, `stealify-cc.exe` hardlink)
    └── b8g-cc-component.c           ← OCI 1.1 component wrapper exposing the `B8gCc` OCI class (`b8g_cc.mts`)
```

Key entrypoints: [`src/host-util.h`](src/host-util.h), [`holo-compiler/holo-compiler.c`](holo-compiler/holo-compiler.c), [`holo-compiler/holo-gate.mts`](holo-compiler/holo-gate.mts), [`holo-compiler/oci-index.json`](holo-compiler/oci-index.json), [`holo-compiler/oci-b8g-manifest.schema.json`](holo-compiler/oci-b8g-manifest.schema.json), [`b8g-cc/b8g-cc.c`](b8g-cc/b8g-cc.c), and [`b8g-cc/b8g-cc-component.c`](b8g-cc/b8g-cc-component.c).

## OCI 1.1 Builder, Introspector & Runtime (`holo-build` / `holo-inspect` / `holo-run`)
`holo-build.exe`, `holo-inspect.exe`, and `holo-run.exe` are 0-byte multicall hardlinks to `holo-compiler.exe` in `compiler/out/oci/bin/`, alongside `stealify-cc.exe` (hardlink to `b8g-cc.exe`) and the `B8gCc` OCI class (`compiler/out/b8g-cc-oci/b8g_cc.mts`):

```powershell
# Compile StealifyLang `.mts` directly into a 156 B `b8g-b8g` Mem-Container (0 C, 0 LLVM) and execute via `holo-run`
.\out\oci\bin\holo-build.exe --target=b8g-b8g ..\sysroot\policy.mts --module=b8g_policy --out=..\sysroot\.awesome-oci\policy-b8g
.\out\oci\bin\holo-run.exe ..\sysroot\.awesome-oci\policy-b8g policyAdmissible 15 5 3 2 2 1

# Build a C11, StealifyLang C++20, or StealifyLang `.mts` source into a runnable OCI 1.1 Container (+ `<module>.mts` class)
.\out\oci\bin\holo-build.exe ..\sysroot\policy.mts --module=b8g_policy --out=..\sysroot\.awesome-oci\b8g-policy

# Build `b8g-cc-component.c` into the `B8gCc` OCI 1.1 class (`b8g_cc.mts`)
.\out\oci\bin\holo-build.exe b8g-cc\b8g-cc-component.c --module=b8g_cc --out=out\b8g-cc-oci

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
