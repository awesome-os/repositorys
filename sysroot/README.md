# `sysroot/` — `b8g-c` + `B8G-SI` (The Single AwesomeOs Sysroot)

AwesomeOs ships **one** sysroot (`b8g-c`) built on **5 orthogonal post-POSIX system interface verbs (`B8G-SI`)**.
Legacy standards (WASI, POSIX/musl, Node) map cleanly **on top** of `sysroot/`, never the other way around:

```
interface/core/wasi/   ← legacy POSIX-WASI adapter (FD table, seek, errno)
         ↓
sysroot/               ← B8G-SI (5 native Mode B verbs) + b8g-c (zero POSIX!)
         ↓
kernel/                ← b8g-abi.h + freestanding b8g-kernel.c (zero deps)
```

| File | Purpose |
| :--- | :--- |
| [`include/b8g-si.h`](include/b8g-si.h) | 5 orthogonal B8G-SI verbs (`CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`, `ENTROPY`, `RELEASE`) + host binding API. |
| [`b8g-si.c`](b8g-si.c) | Freestanding C11 host implementation over `kernel/b8g-kernel.c`. |
| [`include/b8g-c.h`](include/b8g-c.h) | Guest-side freestanding C11 primitives (`b8g_c_*`, `b8g_memcpy`/`memset`/`memcmp`/`strlen`). |
| [`include/b8g-policy.h`](include/b8g-policy.h) | Outer book entry joining [`src/policy-axes.h`](src/policy-axes.h), [`src/policy-admissibility.h`](src/policy-admissibility.h), [`src/policy-meet.h`](src/policy-meet.h), and [`src/policy-guard.h`](src/policy-guard.h) (32-byte execution policy, monotonic meet $\sqcap$, and `b8g_guard_vtable_t` adapter). |
| [`policy.mts`](policy.mts) | Canonical StealifyLang policy module compiling via `stealify-compile` / `b8g-compile` to both a standalone `.b8g` Volume and a flat OCI 1.1 Container (`--target=b8g-b8g`). |
| [`b8g-c-test.c`](b8g-c-test.c) | Standalone B8G-SI test (depends **only** on `kernel/` + `sysroot/`). |
| [`b8g-policy-test.c`](b8g-policy-test.c) | End-to-end policy gate → `b8g_kernel_materialize()` → Mode B ring test. |

## Build & Test (LLVM/Clang or `b8g-cc`)
```powershell
clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I../kernel -Iinclude ../kernel/b8g-kernel.c b8g-si.c b8g-c-test.c -o b8g-c-test.exe
.\b8g-c-test.exe
```
