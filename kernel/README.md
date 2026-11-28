# B8G-ABI & Microkernel (`kernel/`)
Pure freestanding C11/C++11 interface dispatch ABI and capability-dispatch microkernel — zero Zig, zero libc, zero heap allocation. Compiles directly with LLVM/Clang (`clang` + `lld`).

| File | Purpose |
| :--- | :--- |
| [`b8g-abi.h`](b8g-abi.h) | Single ABI header: Component ABI v2 (`'LOAB'`, `component_api_t`), `B8gAbiHeader` v3, `b8g_task_arena_t`, `b8g_ring_entry_t`, `b8g_guard_vtable_t`, declarative `b8g_task_spec_t`, Mode B ring helpers. |
| [`b8g-abi.hpp`](b8g-abi.hpp) | Zero-overhead C++11 wrapper (`component::` / `b8g::` — `Args`, `Module`, `VTableRef<T>`). |
| [`b8g-kernel.h`](b8g-kernel.h) | Freestanding C11 microkernel API (`b8g_kernel_t`). |
| [`b8g-kernel.c`](b8g-kernel.c) | Freestanding C11 implementation (compiles with `-ffreestanding` for x86_64, aarch64, riscv64, wasm32). |
| [`b8g-kernel-test.c`](b8g-kernel-test.c) | Standalone host test suite (10 suites). |
| [`b8g-isa.h`](b8g-isa.h) | Capability-native 32-bit `b8g-b8g` ISA specification (16 general + 16 sealed capability registers). |
| [`b8g-cpu.c`](b8g-cpu.c) | Reference freestanding `b8g-b8g` CPU emulator + test ([`b8g-cpu-test.c`](b8g-cpu-test.c)). |
| [`boot/b8g-boot.h`](boot/b8g-boot.h) | Shared freestanding `.b8g` Volume boot core (`0` libc) reused by UEFI and Linux OCI boot adapters. |
| [`boot/uefi-boot.c`](boot/uefi-boot.c) | Bare-metal UEFI x86_64 PE32+ boot adapter (`holo-boot.efi` / `BOOTX64.EFI`, verified live on Hyper-V Gen 2). |
| [`boot/linux-boot.c`](boot/linux-boot.c) | Freestanding Linux x86_64 static ELF boot adapter (`holo-boot.elf`, 4 raw syscalls, `FROM scratch`, verified live on `wslc`). |
| [`linker.ld`](linker.ld) | RISC-V 64 OpenSBI S-mode linker script (`0x80200000`). |
| [`ARCHITECTURAL_EXPLAINER.md`](ARCHITECTURAL_EXPLAINER.md) | Architecture overview. |

## Aligned Boot Stack (`kernel/boot/`)
Materialize and boot the exact same `.b8g` Volume across host, bare-metal UEFI, and Linux OCI containers via `holo-boot`:
```powershell
..\compiler\out\oci\bin\holo-boot.exe ..\compiler\out\boot\init.b8g
..\compiler\out\oci\bin\holo-boot.exe --uefi ..\compiler\out\boot\init.b8g --out=..\compiler\out\boot\awesome-os.iso
..\compiler\out\oci\bin\holo-boot.exe --libcontainer ..\compiler\out\boot\init.b8g --out=..\compiler\out\boot\awesome-os-wslc.tar
```

## Build & Verify (LLVM/Clang)
```powershell
# Run all 10 kernel C11 test suites
clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I. b8g-kernel.c b8g-kernel-test.c -o b8g-kernel-test.exe
.\b8g-kernel-test.exe

# Freestanding cross-compile check (zero stdlib — works on all architectures)
clang --target=x86_64-linux-gnu -std=c11 -ffreestanding -O2 -Wall -Wextra -Wpedantic -Werror -c b8g-kernel.c -o b8g-kernel-x64.o
clang --target=aarch64-linux-gnu -std=c11 -ffreestanding -O2 -Wall -Wextra -Wpedantic -Werror -c b8g-kernel.c -o b8g-kernel-arm64.o
clang --target=riscv64-unknown-none-elf -mcmodel=medany -std=c11 -ffreestanding -O2 -Wall -Wextra -Wpedantic -Werror -c b8g-kernel.c -o b8g-kernel-rv64.o
clang --target=wasm32-wasip1 -std=c11 -ffreestanding -O2 -Wall -Wextra -Wpedantic -Werror -c b8g-kernel.c -o b8g-kernel.wasm.o
```

> **Note on `linker.ld`:** `b8g-kernel.c` and `b8g-abi.h` are 100% architecture-independent. Only
> `linker.ld` is RISC-V 64 / OpenSBI specific (`0x80200000`). Host OS, VM, and WASM builds do not
> use `linker.ld`; bare-metal `x86_64`/`aarch64` builds pair `b8g-kernel.c` with UEFI
> (`-Wl,/subsystem:efi_application`) or an arch-specific Limine linker script.
