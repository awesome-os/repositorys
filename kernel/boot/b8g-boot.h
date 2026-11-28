/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * kernel/boot/b8g-boot.h - Shared Freestanding B8G Volume Boot Core.
 *
 * Zero libc, zero OS headers. Reused identically by:
 *   - kernel/boot/uefi-boot.c  (Bare-Metal UEFI x86_64 PE32+ -> BOOTX64.EFI)
 *   - kernel/boot/linux-boot.c (Linux OCI Container ELF64   -> b8g-boot)
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../b8g-isa.h"
#include "../b8g-kernel.h"

/* Freestanding memory primitives shared by UEFI PE32+ and Linux static ELF64 */
void *memset(void *dst, int c, size_t n) {
  volatile uint8_t *p = (volatile uint8_t *)dst;
  for (size_t i = 0; i < n; ++i) p[i] = (uint8_t)c;
  return dst;
}

void *memcpy(void *dst, const void *src, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  const uint8_t *s = (const uint8_t *)src;
  for (size_t i = 0; i < n; ++i) d[i] = s[i];
  return dst;
}

/* B8G Volume (`.b8g`) layout (matches compiler/holo-compiler/src/oci/oci-volume.h) */
typedef struct {
  uint64_t magic, version, count, total_bytes, reserved[2];
} b8g_vol_hdr_t;

typedef struct {
  uint64_t key_hash64, blob_off, blob_len;
  char name[39];
  uint8_t kind;
} b8g_vol_entry_t;

typedef void (*b8g_boot_print_fn)(void *ctx, const char *ascii);

static b8g_kernel_t g_b8g_kernel;
static uint8_t g_b8g_vol_buf[65536];

static uint64_t b8g_boot_fnv1a64(const char *s) {
  uint64_t h = 14695981039346656037ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
    h ^= (uint64_t)(*p);
    h *= 1099511628211ULL;
  }
  return h;
}

static void b8g_boot_print_u64(b8g_boot_print_fn print, void *ctx, uint64_t v) {
  char tmp[32], out[32];
  size_t n = 0;
  if (v == 0u) tmp[n++] = '0';
  else {
    while (v > 0u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
  }
  for (size_t i = 0; i < n; ++i) out[i] = tmp[n - 1u - i];
  out[n] = '\0';
  print(ctx, out);
}

static const b8g_vol_entry_t *b8g_boot_vol_find(const uint8_t *vol, const char *fn_name) {
  const b8g_vol_hdr_t *h = (const b8g_vol_hdr_t *)vol;
  if (h->magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || h->version != 3u) return NULL;
  const b8g_vol_entry_t *entries = (const b8g_vol_entry_t *)(vol + sizeof(b8g_vol_hdr_t));
  uint64_t want = b8g_boot_fnv1a64(fn_name);
  uint64_t lo = 0u, hi = h->count;
  while (lo < hi) {
    uint64_t mid = lo + ((hi - lo) >> 1);
    if (entries[mid].key_hash64 < want) lo = mid + 1u;
    else if (entries[mid].key_hash64 > want) hi = mid;
    else return &entries[mid];
  }
  return NULL;
}

static bool b8g_boot_vol_run_fn(const uint8_t *vol, const char *fn_name,
                                uint64_t a0, uint64_t a1, uint64_t *out) {
  const b8g_vol_entry_t *e = b8g_boot_vol_find(vol, fn_name);
  if (!e || e->blob_len == 0u) return false;
  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.r[1] = a0;
  cpu.r[2] = a1;
  const uint32_t *code = (const uint32_t *)(vol + e->blob_off);
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, code, (uint32_t)(e->blob_len / 4u), 4096u);
  if (trap != B8G_TRAP_HALTED) return false;
  if (out) *out = cpu.r[0];
  return true;
}

static bool b8g_boot_run(const char *platform, const char *nl,
                         b8g_boot_print_fn print, void *ctx,
                         const uint8_t *vol, uint64_t vol_len,
                         const char *vol_label) {
  print(ctx, "======================================================="); print(ctx, nl);
  print(ctx, " AwesomeOs B8G Microkernel ("); print(ctx, platform); print(ctx, ")"); print(ctx, nl);
  print(ctx, "======================================================="); print(ctx, nl);

  b8g_kernel_init(&g_b8g_kernel, NULL);
  print(ctx, "[kernel] b8g-kernel initialized (0 libc, 0 runtime bloat)"); print(ctx, nl);

  if (!vol || vol_len < sizeof(b8g_vol_hdr_t)) {
    print(ctx, "[fail]   missing or truncated "); print(ctx, vol_label); print(ctx, nl);
    return false;
  }

  const b8g_vol_hdr_t *vh = (const b8g_vol_hdr_t *)vol;
  if (vh->magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || vh->version != 3u) {
    print(ctx, "[fail]   invalid .b8g magic in "); print(ctx, vol_label); print(ctx, nl);
    return false;
  }

  print(ctx, "[boot]   loaded "); print(ctx, vol_label); print(ctx, " (");
  b8g_boot_print_u64(print, ctx, vol_len);
  print(ctx, " bytes, ");
  b8g_boot_print_u64(print, ctx, vh->count);
  print(ctx, " fn blobs)"); print(ctx, nl);

  uint64_t r_init = 0, r_ready = 0, r_req = 0;
  if (b8g_boot_vol_run_fn(vol, "init", 0u, 0u, &r_init) &&
      b8g_boot_vol_run_fn(vol, "readiness", 0x23u, 0u, &r_ready) &&
      r_init != 0u && r_ready != 0u &&
      b8g_boot_vol_run_fn(vol, "handleRequest", 10u, 12u, &r_req)) {
    print(ctx, "[b8g]    init()                => "); b8g_boot_print_u64(print, ctx, r_init); print(ctx, nl);
    print(ctx, "[b8g]    readiness(0x23)       => "); b8g_boot_print_u64(print, ctx, r_ready); print(ctx, nl);
    print(ctx, "[b8g]    handleRequest(10, 12) => "); b8g_boot_print_u64(print, ctx, r_req); print(ctx, nl);
    (void)b8g_boot_vol_run_fn(vol, "preStop", 0u, 0u, NULL);
    (void)b8g_boot_vol_run_fn(vol, "dispose", 0u, 0u, NULL);
    print(ctx, "[ok]     AwesomeOs B8G boot PASSED!"); print(ctx, nl);
    return true;
  }
  print(ctx, "[fail]   B8G lifecycle execution failed"); print(ctx, nl);
  return false;
}
