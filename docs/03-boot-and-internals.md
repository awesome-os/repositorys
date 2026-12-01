# 03 — Boot Editions (`b8g-boot-*`), Kernel, Sysroot & Raw `b8g-cc`

> Reference chapter for systems engineers (and LLM audits). For the formal specification,
> see [`ARCHITECTURE.md`](../ARCHITECTURE.md).

---

## 1. Six Aligned `b8g-boot-*` Editions (Materialize Only What You Need)

Every environment boots the exact same **`.b8g`** Volume. You only materialize the edition(s)
you actually target (e.g. using `b8g-boot-libcontainer` in `wslc`/Docker requires neither
`b8g-boot.exe` nor `b8g-boot.efi`):

| Edition | Source / Artifact | Target Environment | Command |
| :--- | :--- | :--- | :--- |
| **`b8g-boot`** | `b8g-boot.exe` *(optional host binary)* | Native host (`b8g-cpu` / Tier-1 JIT) | `b8g-boot init.b8g` |
| **`b8g-boot-uefi`** | [`kernel/boot/uefi-boot.c`](../kernel/boot/uefi-boot.c) → `b8g-boot.efi` (`14.3 KB` PE32+) | Bare-metal UEFI / Hyper-V Gen 2 (`awesome-os.iso`) | `b8g-boot --uefi init.b8g --out=awesome-os.iso` |
| **`b8g-boot-libcontainer`** | [`kernel/boot/linux-boot.c`](../kernel/boot/linux-boot.c) → `b8g-boot.elf` (`12.4 KB` static ELF, 4 raw syscalls, `0` libc) | `wslc` / Docker / Podman / K8s (`FROM scratch` OCI `.tar`) | `b8g-boot --libcontainer init.b8g --out=awesome-os-wslc.tar` |
| **`b8g-boot-web`** | [`kernel/boot/web-boot.c`](../kernel/boot/web-boot.c) → `b8g-boot.wasm` (freestanding `wasm32`, `0` Emscripten) | Browser, Cloudflare Workers, Deno, Bun, WASI | `b8g-boot --web --out=b8g-boot.wasm` |
| **`b8g-boot-riscv64`** | [`kernel/boot/riscv-boot.c`](../kernel/boot/riscv-boot.c) (freestanding `riscv64-b8g` OpenSBI + UART0, supersedes legacy Zig prototype) | Bare-metal RISC-V 64 / QEMU OpenSBI (`kernel/linker.ld`) | `b8g-cc --target=riscv64-b8g -c kernel\boot\riscv-boot.c` |
| **`b8g-boot-node`** | [`interface/core/b8g-kernel/nodejs/`](../interface/core/b8g-kernel/nodejs/nodejs.md) (`b8g-abi.node` + `b8g-jit.dll`) | Node.js ESM (`0` `node-gyp`) | See [Chapter 02](./02-stealify-and-js.md) |
| **`b8g-boot-v8`** | `b8g-build --target=v8` (`v8::CFunction`) + [`lo/node-abi/`](../interface/core/b8g-kernel/lo/node-abi/node_abi_lo.c) | Direct V8 isolate (`0` `api.js` / `gen.js`) | `b8g-build --target=v8 src.mts --module=m --out=out` |

Both bare-metal UEFI and Linux OCI share the single freestanding boot core
[`kernel/boot/b8g-boot.h`](../kernel/boot/b8g-boot.h) (`0` libc, freestanding 7-axis
[`b8g-lattice.h`](../sysroot/include/b8g-lattice.h) admissibility gate, live 4 KB `B8G_ARENA_V1`
+ `B8G_SI_OP_STREAM_PUSH` console ring for `b8gPrint("...")`, generic `init → readiness(caps) → main(caps)`,
and in-kernel materialization of embedded child `vol` containers). On UEFI, [`uefi-boot.c`](../kernel/boot/uefi-boot.c)
adds a GOP framebuffer status bar and an interactive `[r] re-boot · [l] b8g-ls · [q] exit` shell.

---

## 2. Core Stack Map (`kernel/` · `sysroot/` · `compiler/` · `interface/`)

- **`kernel/`** — Pure freestanding C11 microkernel & ABI (zero libc, zero OS headers):
  - [`b8g-abi.h`](../kernel/b8g-abi.h) / [`b8g-abi.hpp`](../kernel/b8g-abi.hpp): Component ABI v2 (`'LOAB'`), `B8gAbiHeader` v3, `b8g_task_arena_t`, `b8g_ring_entry_t`, `b8g_guard_vtable_t`, `b8g_task_spec_t`.
  - [`b8g-kernel.c`](../kernel/b8g-kernel.c): Round-robin capability dispatcher + zero-zombie consumer-counted RAM wipe.
  - [`b8g-isa.h`](../kernel/b8g-isa.h) / [`b8g-cpu.c`](../kernel/b8g-cpu.c): 32-bit capability ISA + freestanding emulator.
  - [`boot/`](../kernel/boot/b8g-boot.h): Shared `b8g-boot.h` + `uefi-boot.c` + `linux-boot.c`.
- **`sysroot/`** — Single AwesomeOs sysroot (`b8g-c`, zero POSIX):
  - [`include/b8g-si.h`](../sysroot/include/b8g-si.h) / [`b8g-si.c`](../sysroot/b8g-si.c): 5 post-POSIX verbs (`CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`).
  - [`include/b8g-lattice.h`](../sysroot/include/b8g-lattice.h) / [`lattice.mts`](../sysroot/lattice.mts): 32-byte 7-axis execution lattice gate.
- **`compiler/`** — Pure C11 LLVM 22 toolchain + separated format tooling (zero PowerShell, zero Node for C builds, zero Zig, zero OpenSSL):
  - [`b8g-build/`](../compiler/b8g-build/b8g-build.c): Native `.b8g` Volume & StealifyLang ISA compiler (`b8g-build`, `stealify-build`, `b8g-ls`/`b8g-find`/`b8g-grep`, `b8g-boot`, `b8g-diff`, `b8g-snapshot`, `b8g-run`, `gate`).
  - [`oci/`](../compiler/oci/README.md): Centralized OCI 1.1 CAS & outer `index.json` tooling (`oci-cas-add.mts`, `oci-ls.mts`, `oci-find.mts`, `oci-grep.mts`, `oci-b8g-manifest.schema.json`, `oci-index.json`, `include/oci-*.h`) targeting the single root `.awesome-oci/` store.
  - [`b8g-cc/b8g-cc.c`](../compiler/b8g-cc/b8g-cc.c): Raw C11/C++20 cross-compiler driver (`--target=<arch>-b8g`).
  - [`adapters/`](../compiler/adapters/rv64-adapter.mts): Pure StealifyLang target adapters (`x64`, `arm64`, `rv64`, `wasm32`).
- **`interface/`** — Legacy & ecosystem adapters layered strictly on top of `sysroot/` + `kernel/` (`b8g-compute-engine`):
  - `stealify-lang/` (author in `.mts` + template literals → reversible C materialization into `bootstrap-c/`), `display/` (universal HTML `<html-*>` + `b8g/display/sectium`), `shells/` (Hyprland Win/Linux/macOS, GNOME/Mutter, KDE/KWin, Qt QPA), `kernel/` (`WHP`/`KVM` + 7 OASIS VirtIO + `vulkan-1.dll` + `oci-kernel.wasm`), `ai-sandboxes/` (`native-ai-sandbox`, `agy-box`), `core/{b8g-kernel,wasi,chromium}/`.

---

## 3. Raw `b8g-cc` Cross-Compilation & Self-Hosting Bootstrap

`b8g-cc` cross-compiles freestanding code natively from Windows (zero WSL, zero Zig) via
self-hosted LLVM 22 (`clang` + `lld-link` + `ld.lld` + `wasm-ld`):

```powershell
# 1. Seed & self-host local OCI 1.1 CAS (7 deduplicated SHA-512 LLVM 22.1.8 blobs)
cd compiler
clang -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror b8g-build\b8g-build.c -o b8g-build-seed.exe
.\b8g-build-seed.exe bootstrap
cd ..

# 2. Verify CAS integrity & 3-gate SHA-512 hashes (ABI / AST / impl)
.\compiler\out\oci\bin\b8g-build.exe check --verify-cas
.\compiler\out\oci\bin\b8g-build.exe gate kernel\b8g-kernel.c --freestanding

# 3. Cross-compile freestanding kernel for all 4 native <arch>-b8g targets
.\compiler\out\oci\bin\b8g-cc.exe --target=x86_64-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-x64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=aarch64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-arm64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=riscv64-b8g -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-rv64.o
.\compiler\out\oci\bin\b8g-cc.exe --target=wasm32-b8g  -std=c11 -O2 -c kernel\b8g-kernel.c -o kernel\k-wasm.o

# 4. Run C11 kernel, sysroot, lattice, WASI, and host-bridge test suites (-Werror)
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c kernel\b8g-kernel-test.c -o kernel\ktest.exe; .\kernel\ktest.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-si.c sysroot\b8g-c-test.c -o sysroot\ctest.exe; .\sysroot\ctest.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror kernel\b8g-kernel.c sysroot\b8g-lattice-test.c -o sysroot\lattice-test.exe; .\sysroot\lattice-test.exe
.\compiler\out\oci\bin\b8g-cc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror -Iinterface\core\wasi kernel\b8g-kernel.c sysroot\b8g-si.c interface\core\wasi\wasi-host.c interface\core\wasi\wasi-test.c -o interface\core\wasi\wtest.exe; .\interface\core\wasi\wtest.exe
```

Back to: **[Table of Contents](./README.md)** · **[ARCHITECTURE.md](../ARCHITECTURE.md)**
