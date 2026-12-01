---
name: b8g-build-toolchain
description: >-
  Self-hosted pure-C11 LLVM 22 toolchain (b8g-cc, b8g-build, stealify-build, b8g-ls, b8g-diff,
  b8g-snapshot, b8g-boot) in e:\awesome-os-repositorys. Covers --target=<arch>-b8g
  cross-compilation, 3-gate SHA-512 (ABI/AST/impl) verification, flat OCI 1.1 CAS, and
  zero-Zig / zero-WSL / zero-Node native Windows builds.
---

# `b8g-cc`, `b8g-build` & `stealify-build` Pure-C11 Toolchain

> **Authoritative Spec:** [`ARCHITECTURE.md` §4–§6](../../../ARCHITECTURE.md) · **Internals:** [`docs/03-boot-and-internals.md`](../../../docs/03-boot-and-internals.md)  
> **Replaces:** Legacy `holo-compiler`, `zig cc` cross-compilation, `.b8p` object packs, and `holo-pm` / `holo-ffi`.

---

## 1. Self-Hosted Toolchain (`compiler/out/oci/bin/`)

Zero Zig, zero WSL, zero Node, zero PowerShell, zero OpenSSL required to compile:

| Binary | Role |
| :--- | :--- |
| `b8g-cc.exe` | Pure C11/C++20 cross-compiler driver over self-hosted LLVM 22 (`clang`, `lld-link`, `ld.lld`, `wasm-ld`). |
| `b8g-build.exe` | Multicall OCI 1.1 CAS builder (`bootstrap`, `check --verify-cas`, `gate`, `--target=b8g-b8g\|b8g-si\|v8\|c11`, `--cas`, `--store=flat`, `--embed`). |
| `stealify-build.exe` | Compiles StealifyLang `.mts` directly to `.b8g` Volumes (`0` C, `0` LLVM). |
| `b8g-ls.exe` / `b8g-inspect.exe` | Inspects flat OCI CAS and `.b8g` Volumes with byte-detected kinds (`bin`/`txt`/`exe`/`vol`). |
| `b8g-diff.exe` / `b8g-snapshot.exe` | Btrfs-style CoW diff, delta snapshot, tombstone tracking, and `--restore`. |
| `b8g-boot.exe` / `b8g-run.exe` | Materializes & executes `.b8g` containers (host, `--uefi`, `--libcontainer`, `--web`). |

---

## 2. Native `<arch>-b8g` Cross-Compilation Targets

`b8g-cc.exe` auto-injects `-ffreestanding -D__B8G__=1 -Ikernel -Isysroot/include`:

```powershell
$bin = '.\compiler\out\oci\bin'

& "$bin\b8g-cc.exe" --target=x86_64-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-x64.o
& "$bin\b8g-cc.exe" --target=aarch64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-arm64.o
& "$bin\b8g-cc.exe" --target=riscv64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-rv64.o
& "$bin\b8g-cc.exe" --target=wasm32-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-wasm.o
```

---

## 3. 3-Gate SHA-512 Rolling Verification (`b8g-build gate`)

Before rolling any C11/C++20 component or upstream dependency, enforce all 3 ordered SHA-512 gates:
1. **`app.b8g.gate.abi_hash`** (`-fdump-record-layouts`) — if unchanged, zero downstream consumers rebuild.
2. **`app.b8g.gate.ast_hash`** (`-ast-dump=json`, loc/id stripped) — skips comment/format-only churn.
3. **`app.b8g.gate.impl_hash`** (`-O2` object SHA-512 + runtime test verification).

```powershell
& "$bin\b8g-build.exe" check --verify-cas
& "$bin\b8g-build.exe" gate kernel\b8g-kernel.c --freestanding
```

---

## 4. Standard Build & Boot Cycle

```powershell
$bin  = '.\compiler\out\oci\bin'
$boot = '.\compiler\out\boot'

# Build child + root .b8g Volume with embedded child
& "$bin\stealify-build.exe" .\sysroot\lattice.mts "$boot\lattice.b8g"
& "$bin\stealify-build.exe" .\docs\examples\js-b8g-print.mts "$boot\init.b8g" "--embed=lattice:$boot\lattice.b8g"

# Inspect, diff, snapshot, and boot across editions
& "$bin\b8g-ls.exe" "$boot\init.b8g"
& "$bin\b8g-boot.exe" "$boot\init.b8g"
& "$bin\b8g-boot.exe" --libcontainer "$boot\init.b8g" --out="$boot\awesome-os-wslc.tar"
& "$bin\b8g-boot.exe" --uefi "$boot\init.b8g" --out="$boot\awesome-os.iso"
& "$bin\b8g-boot.exe" --web --out="$boot\b8g-boot.wasm"
```

---

## 5. Central `.awesome-oci/` CAS & Two-Stage External Directory Ingest (`compiler/oci/`)

Use [`compiler/oci/oci-cas-add.mts`](../../../compiler/oci/oci-cas-add.mts) + `oci-{ls,find,grep}.mts` to consolidate nested `.awesome-oci` stores or index large external binary directories (such as `D:\Sectium`) without duplicating gigabytes until needed:

```powershell
# Rolling migration of nested .awesome-oci units into root .awesome-oci/index.json
node compiler\oci\oci-cas-add.mts --scan --skip-corrupt

# Stage 1: SHA-512 index + byte-classify external dir (zero blob duplication)
node compiler\oci\oci-cas-add.mts --ingest-dir D:\Sectium --ref sectium/display-win64 --index-only

# Stage 2 (later, when ready to materialize blobs into central CAS):
node compiler\oci\oci-cas-add.mts --ingest-dir D:\Sectium --ref sectium/display-win64

# Query & verify central CAS
node compiler\oci\oci-ls.mts
node compiler\oci\oci-find.mts sectium
node compiler\oci\oci-grep.mts chrome.dll
node compiler\oci\oci-cas-add.mts --verify
```
