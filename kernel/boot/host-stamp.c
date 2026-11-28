/* SPDX-License-Identifier: BSD-3-Clause */
/* kernel/boot/host-stamp.c - Stamped B8G Volume runner (.exe / .elf / .wasm). */
#if !defined(__wasm__) && !defined(__linux__)
#define memset b8g_stamp_memset
#define memcpy b8g_stamp_memcpy
#endif
#include "b8g-boot.h"
#if !defined(__wasm__) && !defined(__linux__)
#undef memset
#undef memcpy
#endif

#ifndef B8G_EMBEDDED_VOL_HEADER
#error "B8G_EMBEDDED_VOL_HEADER must be defined"
#endif
#include B8G_EMBEDDED_VOL_HEADER

#if defined(__wasm__)
static char g_stamp_log[8192];
static uint32_t g_stamp_log_len = 0u;

static void stamp_print_cb(void *ctx, const char *ascii) {
  (void)ctx;
  for (size_t i = 0u; ascii[i] != '\0'; ++i) {
    if (g_stamp_log_len + 1u < (uint32_t)sizeof(g_stamp_log)) {
      g_stamp_log[g_stamp_log_len++] = ascii[i];
    }
  }
  g_stamp_log[g_stamp_log_len] = '\0';
}

__attribute__((export_name("b8g_web_log_ptr")))
const char *b8g_web_log_ptr(void) { return g_stamp_log; }

__attribute__((export_name("b8g_web_log_len")))
uint32_t b8g_web_log_len(void) { return g_stamp_log_len; }

__attribute__((export_name("b8g_boot_run_embedded")))
uint32_t b8g_boot_run_embedded(void) {
  (void)g_b8g_vol_buf;
  g_stamp_log_len = 0u;
  g_stamp_log[0] = '\0';
  return b8g_boot_run("WebAssembly Stamped", "\n", stamp_print_cb, NULL,
                      kB8gEmbeddedVol, (uint64_t)kB8gEmbeddedVolLen, "embedded.b8g") ? 1u : 0u;
}
#elif defined(__linux__)
static long stamp_syscall3(long num, long a1, long a2, long a3) {
  long ret;
  __asm__ volatile("syscall" : "=a"(ret) : "a"(num), "D"(a1), "S"(a2), "d"(a3) : "rcx", "r11", "memory");
  return ret;
}

static void stamp_print_cb(void *ctx, const char *ascii) {
  (void)ctx;
  size_t n = 0u;
  while (ascii[n]) ++n;
  if (n > 0u) (void)stamp_syscall3(1, 1, (long)ascii, (long)n);
}

__attribute__((force_align_arg_pointer))
void _start(void) {
  (void)g_b8g_vol_buf;
  bool ok = b8g_boot_run("Linux x86_64 Stamped", "\n", stamp_print_cb, NULL,
                         kB8gEmbeddedVol, (uint64_t)kB8gEmbeddedVolLen, "embedded.b8g");
  (void)stamp_syscall3(60, ok ? 0 : 1, 0, 0);
  for (;;) {}
}
#else
#include <stdio.h>

static void stamp_print_cb(void *ctx, const char *ascii) {
  (void)ctx;
  size_t n = 0u;
  while (ascii[n]) ++n;
  if (n > 0u) (void)fwrite(ascii, 1u, n, stdout);
}

int main(void) {
  (void)g_b8g_vol_buf;
  bool ok = b8g_boot_run("Win64 Native Stamped", "\n", stamp_print_cb, NULL,
                         kB8gEmbeddedVol, (uint64_t)kB8gEmbeddedVolLen, "embedded.b8g");
  (void)fflush(stdout);
  return ok ? 0 : 1;
}
#endif
