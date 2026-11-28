# `compiler/` — AwesomeOs Native C11 `b8g-cc` & `holo-compiler`

Pure native C11 compiler & OCI 1.1 CAS toolchain over upstream LLVM 22 (`clang` + `lld`) —
**zero PowerShell, zero Node, zero Zig, zero OpenSSL**.

```
compiler/
├── src/
│   ├── b8g-prelude.h                ← Shared host C11 prelude & MSVC/POSIX compatibility macros
│   └── host-util.h                  ← Shared host utilities (fs, path, process, hardlink helpers)
├── adapters/                        ← Pure StealifyLang target adapters (x64, arm64, rv64, wasm32)
├── holo-compiler/
│   ├── holo-compiler.c              ← Multicall entry: bootstrap, check, pack-oci, pack-vol, pack-iso, pack-oci-tar, boot, ls, gate, build, inspect, run
│   ├── holo-gate.mts                ← StealifyLang 3-gate validator module
│   ├── holo-index.mts               ← StealifyLang `.b8g` binary index spec (`volume.b8g` dynamic stamping rule)
│   ├── holo-jit-component.c         ← In-process `holo-jit.dll` (zero-Node `b8g\`...\`` Tier-1 W^X JIT)
│   ├── src/
│   │   ├── oci/
│   │   │   ├── sha512.h             ← Zero-dep FIPS-180-4 SHA-512 + SHA-256 implementation
│   │   │   ├── oci-index.h          ← OCI 1.1 index & CAS blob reader/writer
│   │   │   ├── oci-gate.h           ← 3-gate (ABI / AST / impl SHA-512) verifier
│   │   │   ├── inspect-component.h  ← Zero-drift component recorder (interface.v1+json, --ts, runtime-agnostic --mts)
│   │   │   ├── oci-build.h          ← OCI 1.1 Container / Volume builder (`--cas`, `--store=flat`, `bin`/`txt`/`exe`/`vol` kind)
│   │   │   ├── oci-volume.h         ← `.b8g` Volume packer, El Torito UEFI ISO, `FROM scratch` OCI tar, `b8g-ls`, `b8g-boot`
│   │   │   └── oci-run.h            ← SHA-512 verified + b8g-policy gated OCI & Tier-1 JIT runtime (`holo-run`)
│   │   └── stealify/
│   │       ├── stealify-ast.h       ← Single StealifyLang AST + constant folding + Rollup-style tree-shaking
│   │       ├── stealify-to-b8g.h    ← Native `b8g-b8g` 32-bit ISA emitter (0 C, 0 LLVM)
│   │       ├── b8g-jit-x64.h        ← Tier-1 W^X x86_64 Template JIT
│   │       ├── stealify-to-c11.h    ← Freestanding C11 backend
│   │       ├── stealify-to-b8g-si.h ← Freestanding B8G-SI WASI-replacement backend (0 POSIX, 0 libc)
│   │       └── stealify-to-v8.h     ← Direct V8 Fast-API (`v8::CFunction`) backend
│   ├── oci-index.json               ← Single source of truth: LLVM 22.1.8 commit + 7 SHA-512 multicall blobs
│   └── oci-b8g-manifest.schema.json ← Unified OCI 1.1 + interface.v1 + policy + 3-gate + arena + `b8g.isa.v1` schema
└── b8g-cc/
    ├── b8g-cc.c                     ← Pure C11 compiler driver (auto-root, B8G presets, --legacy 1:1 passthrough, `stealify-cc.exe` hardlink)
    └── b8g-cc-component.c           ← OCI 1.1 component wrapper exposing the `B8gCc` OCI class (`b8g_cc.mts`)
```

Key entrypoints: [`src/host-util.h`](src/host-util.h), [`holo-compiler/holo-compiler.c`](holo-compiler/holo-compiler.c), [`holo-compiler/holo-gate.mts`](holo-compiler/holo-gate.mts), [`holo-compiler/holo-index.mts`](holo-compiler/holo-index.mts), [`holo-compiler/oci-index.json`](holo-compiler/oci-index.json), [`b8g-cc/b8g-cc.c`](b8g-cc/b8g-cc.c), and [`b8g-cc/b8g-cc-component.c`](b8g-cc/b8g-cc-component.c).

## OCI 1.1 & B8G Multicall CLI (`holo-build` · `holo-inspect` · `holo-run` · `b8g-ls` · `b8g-boot`)
`holo-build.exe`, `holo-inspect.exe`, `holo-run.exe`, `b8g-ls.exe`, and `b8g-boot.exe` are 0-byte multicall hardlinks to `holo-compiler.exe` in `compiler/out/oci/bin/`, alongside `stealify-cc.exe` (hardlink to `b8g-cc.exe`) and `holo-jit.dll`:

```powershell
# Compile StealifyLang `.mts` directly into a universal `b8g-b8g` Mem-Container (0 C, 0 LLVM) and execute via Tier-1 JIT
.\out\oci\bin\holo-build.exe --target=b8g-b8g ..\sysroot\policy.mts --module=b8g_policy --out=..\sysroot\.awesome-oci\policy-b8g
.\out\oci\bin\b8g-ls.exe ..\sysroot\.awesome-oci\policy-b8g
.\out\oci\bin\holo-run.exe ..\sysroot\.awesome-oci\policy-b8g policyAdmissible 15 5 3 2 2 1

# Flexible CAS storage drivers (hardlink dev store or zero-local-blob flat deploy)
.\out\oci\bin\holo-build.exe --target=b8g-b8g --cas=E:\.awesome-oci --store=flat ..\sysroot\policy.mts --module=b8g_policy --out=out\policy-flat

# Pack any file into a passive, content-typed (bin/txt/exe/vol) OCI 1.1 Volume
.\out\oci\bin\holo-build.exe --volume ..\README.md --out=..\sysroot\.awesome-oci\readme-vol
.\out\oci\bin\b8g-ls.exe ..\sysroot\.awesome-oci\readme-vol

# Aligned b8g-boot: materialize only the target edition you need (host, UEFI ISO, or FROM-scratch libcontainer OCI tar)
.\out\oci\bin\b8g-boot.exe out\boot\init.b8g
.\out\oci\bin\b8g-boot.exe --uefi out\boot\init.b8g --out=out\boot\awesome-os.iso
.\out\oci\bin\b8g-boot.exe --libcontainer out\boot\init.b8g --out=out\boot\awesome-os-wslc.tar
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
