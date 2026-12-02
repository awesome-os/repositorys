/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/lo-verify.c
 *
 * In-RAM Dynamic Linker Proof for `lo` / `stealifylang` (`b8g-lo-abi.h`):
 * Loads `b8g-display-win32.dll` and `whp-linux.dll` into ONE process address space,
 * verifies `B8G_LO_ABI_MAGIC` (0x33564742), shares one 64B-aligned B8G_ARENA_V1,
 * and hands the raw 1024x640 BGRX framebuffer pointer from Display -> VMM with
 * ZERO pipes, ZERO spawn(), and ZERO pixel copies.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include "b8g-lo-abi.h"

typedef struct {
  HMODULE handle;
  b8g_mod_info_fn info;
  b8g_mod_init_fn init;
  b8g_mod_step_fn step;
  b8g_mod_close_fn close;
} loaded_mod_t;

static void *sym(HMODULE m, const char *name) {
  FARPROC p = GetProcAddress(m, name);
  void *out = NULL;
  if (p) { *(FARPROC *)&out = p; }
  return out;
}

static int load_b8g_mod(const char *path, loaded_mod_t *out) {
  out->handle = LoadLibraryA(path);
  if (!out->handle) {
    fprintf(stderr, "[lo-verify] FAIL: LoadLibraryA(%s) err=%lu\n", path, (unsigned long)GetLastError());
    return 0;
  }
  *(void **)&out->info  = sym(out->handle, "b8g_mod_info");
  *(void **)&out->init  = sym(out->handle, "b8g_mod_init");
  *(void **)&out->step  = sym(out->handle, "b8g_mod_step");
  *(void **)&out->close = sym(out->handle, "b8g_mod_close");
  if (!out->info || !out->init || !out->step || !out->close) {
    fprintf(stderr, "[lo-verify] FAIL: missing 4-symbol b8g_mod_* exports in %s\n", path);
    FreeLibrary(out->handle);
    return 0;
  }
  const b8g_lo_info_t *inf = out->info();
  if (!inf || inf->magic != B8G_LO_ABI_MAGIC || inf->abi_version != B8G_LO_ABI_VER) {
    fprintf(stderr, "[lo-verify] FAIL: bad ABI magic in %s\n", path);
    FreeLibrary(out->handle);
    return 0;
  }
  printf("[lo-verify] LINKED %-18s ref=%-22s caps=0x%04X arena>=%uB\n",
         inf->name, inf->oci_ref, inf->caps_mask, inf->arena_min_bytes);
  return 1;
}

int main(void) {
  loaded_mod_t disp, vmm, gpu, wasi, web;
  if (!load_b8g_mod("compiler\\out\\boot\\b8g-display-win32.dll", &disp)) return 1;
  if (!load_b8g_mod("compiler\\out\\boot\\whp-linux.dll", &vmm)) return 2;
  if (!load_b8g_mod("compiler\\out\\boot\\vk-probe.dll", &gpu)) return 3;
  if (!load_b8g_mod("compiler\\out\\boot\\b8g-wasi.dll", &wasi)) return 4;
  if (!load_b8g_mod("compiler\\out\\boot\\b8g-web-slab.dll", &web)) return 5;

  /* Single shared 64KB-aligned B8G_ARENA_V1 in RAM */
  uint64_t arena_bytes = 4u * 1024u * 1024u;
  void *arena = VirtualAlloc(NULL, (SIZE_T)arena_bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!arena) return 6;
  memcpy(arena, "hello-b8g-si-wasi\n", 18u);

  int32_t d_ok = disp.init(arena, arena_bytes);
  int32_t v_ok = vmm.init(arena, arena_bytes);
  int32_t g_ok = gpu.init(arena, arena_bytes);
  int32_t w_ok = wasi.init(arena, arena_bytes);
  int32_t r_ok = web.init(arena, arena_bytes);
  int64_t fb_ptr = disp.step(1u, 0ull);                    /* get raw 1024x640 BGRX ptr */
  int64_t theme_id = disp.step(3u, 1ull);                  /* switch theme -> catppuccin in RAM */
  int64_t attached = vmm.step(3u, (uint64_t)fb_ptr);       /* zero-copy handoff Display -> VMM */
  int64_t virtio_ok = vmm.step(5u, 0ull);                  /* OASIS virtio-mmio v2 blk selftest */
  int64_t vk_ok = gpu.step(1u, 0ull);                      /* live vulkan-1.dll vkGetInstanceProcAddr */
  int64_t wasi_ns = wasi.step(1u, 0ull);                   /* WASI clock_time_get via B8G-SI */
  int64_t wasi_wr = wasi.step(2u, 18ull);                  /* WASI fd_write(stdout, 18B) via B8G-SI */
  int64_t wasi_rnd = wasi.step(3u, 0ull);                  /* WASI random_get(16B) via B8G-SI */
  int64_t router_ok = web.step(1u, 0ull);                  /* multi-protocol Slab-SAB router selftest */

  printf("[lo-verify] IN-RAM COMPOSE: disp=%d vmm=%d gpu=%d wasi=%d web=%d vk=%lld fbPtr=0x%llx virtioBlk=%lld wasiWr=%lld router=%lld\n",
         d_ok, v_ok, g_ok, w_ok, r_ok, (long long)vk_ok, (unsigned long long)fb_ptr,
         (long long)virtio_ok, (long long)wasi_wr, (long long)router_ok);
  (void)theme_id; (void)wasi_ns;

  web.close();
  wasi.close();
  gpu.close();
  vmm.close();
  disp.close();
  VirtualFree(arena, 0, MEM_RELEASE);
  FreeLibrary(web.handle);
  FreeLibrary(wasi.handle);
  FreeLibrary(gpu.handle);
  FreeLibrary(vmm.handle);
  FreeLibrary(disp.handle);

  if (d_ok != 1 || v_ok != 1 || g_ok != 1 || w_ok != 1 || r_ok != 1 || vk_ok != 1 ||
      fb_ptr == 0 || attached != 1 || virtio_ok != 1 || wasi_wr != 18 || wasi_rnd != 16 || router_ok != 1) return 7;
  printf("[lo-verify] PASS: 5 B8G C11 modules (Display + WHP-VMM + Vulkan GPU + B8G-SI/WASI + Multi-Proto Web-Slab) linked in ONE process.\n");
  return 0;
}
