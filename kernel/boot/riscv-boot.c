/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * kernel/boot/riscv-boot.c - Freestanding RISC-V 64 OpenSBI Boot Adapter (`b8g-boot-riscv64`).
 *
 * Supersedes the legacy Zig prototype (`holo-microkernel-zig`) with zero Zig, zero libc,
 * reusing the exact same `kernel/boot/b8g-boot.h` as UEFI, Linux libcontainer, and WebAssembly.
 *
 * Cross-compile natively on Windows (zero WSL, zero Zig):
 *   .\compiler\out\oci\bin\b8g-cc.exe --target=riscv64-b8g -std=c11 -O2 \
 *       -Wall -Wextra -Wpedantic -Werror -c kernel\boot\riscv-boot.c -o kernel\boot\riscv-boot.o
 */
#include "b8g-boot.h"

#define B8G_RISCV_UART0_BASE 0x10000000ULL
#define B8G_SBI_EXT_TIME     0x54494D45ULL /* "TIME" */
#define B8G_SBI_EXT_SRST     0x53525354ULL /* "SRST" */

static void riscv_uart_print(void *ctx, const char *ascii) {
  (void)ctx;
  volatile uint8_t *thr = (volatile uint8_t *)(uintptr_t)B8G_RISCV_UART0_BASE;
  for (const char *p = ascii; *p; ++p) {
    *thr = (uint8_t)(*p);
  }
}

static void riscv_sbi_call(uint64_t ext, uint64_t fid, uint64_t a0, uint64_t a1) {
#if defined(__riscv)
  register uint64_t r_a0 __asm__("a0") = a0;
  register uint64_t r_a1 __asm__("a1") = a1;
  register uint64_t r_a6 __asm__("a6") = fid;
  register uint64_t r_a7 __asm__("a7") = ext;
  __asm__ __volatile__("ecall"
                       : "+r"(r_a0)
                       : "r"(r_a1), "r"(r_a6), "r"(r_a7)
                       : "memory");
#else
  (void)ext; (void)fid; (void)a0; (void)a1;
#endif
}

void b8g_boot_riscv_main(uint64_t vol_len) {
  if (vol_len > (uint64_t)sizeof(g_b8g_vol_buf)) vol_len = (uint64_t)sizeof(g_b8g_vol_buf);
  (void)b8g_boot_run("RISC-V 64 OpenSBI", "\n", riscv_uart_print, NULL,
                     g_b8g_vol_buf, vol_len, "/init.b8g");
  riscv_sbi_call(B8G_SBI_EXT_TIME, 0u, 100000u, 0u);
  riscv_sbi_call(B8G_SBI_EXT_SRST, 0u, 0u, 0u);
}
