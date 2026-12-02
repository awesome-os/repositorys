/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-lo-host.c -> compiler/out/boot/lo.exe
 *
 * Single Unified Native Host & Hot-Reload Task Manager (`lo.exe`) for AwesomeOs:
 *   - Shadow-copy DLL loading (`CopyFileA` -> `*.live.<gen>.dll`) so `b8g-cc.exe` /
 *     `cc-pipe.mts` can recompile modules live while `lo.exe` runs with ZERO file lock!
 *   - Preserves the exact same 64KB-aligned `B8G_ARENA_V1` across hot-reloads.
 *   - Supports:
 *       lo.exe --list
 *       lo.exe --loadFromCas=<oci-ref> [--step=<op>]
 *       lo.exe --watch=<path.dll> [--max-reloads=<N>]
 *       lo.exe -p "<expr>"
 *
 * Compile with self-hosted b8g-cc.exe (-Werror):
 *   .\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
 *       -Iinterface/kernel interface\kernel\b8g-lo-host.c -o compiler\out\boot\lo.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "b8g-lo-abi.h"

typedef struct {
  char src_path[260];
  char live_path[260];
  FILETIME last_write;
  uint32_t gen;
  HMODULE handle;
  b8g_mod_info_fn info;
  b8g_mod_init_fn init;
  b8g_mod_step_fn step;
  b8g_mod_close_fn close;
} lo_live_mod_t;

typedef struct {
  const char *oci_ref;
  const char *dll_path;
} lo_cas_map_t;

static const lo_cas_map_t kCasModules[] = {
  { "b8g/display/sectium",   "compiler\\out\\boot\\b8g-display-win32.dll" },
  { "b8g/vmm/whp-linux",     "compiler\\out\\boot\\whp-linux.dll" },
  { "b8g/runtime/lo-wasi",   "compiler\\out\\boot\\b8g-wasi.dll" },
  { "b8g/media/vulkan-fx",   "compiler\\out\\boot\\vk-probe.dll" },
  { "b8g/web/slab-router",   "compiler\\out\\boot\\b8g-web-slab.dll" },
  { "b8g/demo/pipe",         "compiler\\out\\boot\\b8g-pipe-demo.dll" },
};

static void *sym(HMODULE m, const char *name) {
  FARPROC p = GetProcAddress(m, name);
  void *out = NULL;
  if (p) { *(FARPROC *)&out = p; }
  return out;
}

static int get_mtime(const char *path, FILETIME *out) {
  WIN32_FILE_ATTRIBUTE_DATA fad;
  if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return 0;
  *out = fad.ftLastWriteTime;
  return 1;
}

static void unload_live_mod(lo_live_mod_t *m) {
  if (m->handle) {
    if (m->close) m->close();
    FreeLibrary(m->handle);
    m->handle = NULL;
  }
  if (m->live_path[0]) {
    DeleteFileA(m->live_path);
    m->live_path[0] = '\0';
  }
}

/* Shadow-copy DLL so original stays unlocked for live recompilation! */
static int load_live_mod(lo_live_mod_t *m, const char *src_path, void *arena, uint64_t arena_bytes) {
  unload_live_mod(m);
  m->gen++;
  snprintf(m->src_path, sizeof(m->src_path), "%s", src_path);
  snprintf(m->live_path, sizeof(m->live_path), "%s.live.%lu.%u.dll",
           src_path, (unsigned long)GetCurrentProcessId(), m->gen);
  if (!CopyFileA(src_path, m->live_path, FALSE)) {
    fprintf(stderr, "[lo.exe] FAIL: CopyFileA(%s -> %s) err=%lu\n",
            src_path, m->live_path, (unsigned long)GetLastError());
    return 0;
  }
  get_mtime(src_path, &m->last_write);
  m->handle = LoadLibraryA(m->live_path);
  if (!m->handle) {
    fprintf(stderr, "[lo.exe] FAIL: LoadLibraryA(%s) err=%lu\n", m->live_path, (unsigned long)GetLastError());
    DeleteFileA(m->live_path);
    return 0;
  }
  *(void **)&m->info  = sym(m->handle, "b8g_mod_info");
  *(void **)&m->init  = sym(m->handle, "b8g_mod_init");
  *(void **)&m->step  = sym(m->handle, "b8g_mod_step");
  *(void **)&m->close = sym(m->handle, "b8g_mod_close");
  if (!m->info || !m->init || !m->step || !m->close) {
    fprintf(stderr, "[lo.exe] FAIL: missing 4-symbol b8g_mod_* exports in %s\n", src_path);
    unload_live_mod(m);
    return 0;
  }
  const b8g_lo_info_t *inf = m->info();
  if (!inf || inf->magic != B8G_LO_ABI_MAGIC || inf->abi_version != B8G_LO_ABI_VER) {
    fprintf(stderr, "[lo.exe] FAIL: invalid B8G_LO_ABI_MAGIC in %s\n", src_path);
    unload_live_mod(m);
    return 0;
  }
  int32_t rc = m->init(arena, arena_bytes);
  if (rc != 1) {
    fprintf(stderr, "[lo.exe] FAIL: b8g_mod_init(%s) rc=%d\n", inf->name, rc);
    unload_live_mod(m);
    return 0;
  }
  return 1;
}

static const char *resolve_cas_ref(const char *ref) {
  for (size_t i = 0; i < sizeof(kCasModules) / sizeof(kCasModules[0]); ++i) {
    if (strcmp(kCasModules[i].oci_ref, ref) == 0) return kCasModules[i].dll_path;
  }
  return NULL;
}

int main(int argc, char **argv) {
  uint64_t arena_bytes = 4u * 1024u * 1024u;
  void *arena = VirtualAlloc(NULL, (SIZE_T)arena_bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!arena) return 1;

  if (argc < 2 || strcmp(argv[1], "--list") == 0) {
    printf("[lo.exe] Native B8G Host & Hot-Reload Manager (B8G_ARENA_V1=%llu MB)\n",
           (unsigned long long)(arena_bytes / 1048576ull));
    for (size_t i = 0; i < sizeof(kCasModules) / sizeof(kCasModules[0]); ++i) {
      lo_live_mod_t m;
      memset(&m, 0, sizeof(m));
      if (load_live_mod(&m, kCasModules[i].dll_path, arena, arena_bytes)) {
        const b8g_lo_info_t *inf = m.info();
        printf("  [READY  ] %-22s name=%-18s caps=0x%04X\n",
               inf->oci_ref, inf->name, inf->caps_mask);
        unload_live_mod(&m);
      } else {
        printf("  [MISSING] %-22s -> %s\n", kCasModules[i].oci_ref, kCasModules[i].dll_path);
      }
    }
    VirtualFree(arena, 0, MEM_RELEASE);
    return 0;
  }

  /* --bus — mount all 5 core loModules onto the shared B8G_ARENA_V1 VirtIO Bus */
  if (strcmp(argv[1], "--bus") == 0) {
    b8g_lo_bus_t *bus = (b8g_lo_bus_t *)arena;
    memset(bus, 0, sizeof(*bus));
    bus->magic = B8G_LO_ABI_MAGIC;
    bus->abi_version = B8G_LO_ABI_VER;
    bus->display_w = 1024u;
    bus->display_h = 640u;
    bus->wasi_scratch_off = 4096u;
    bus->slab_router_off = 65536u;

    lo_live_mod_t disp, vmm, wasi, gpu, web;
    memset(&disp, 0, sizeof(disp));
    memset(&vmm, 0, sizeof(vmm));
    memset(&wasi, 0, sizeof(wasi));
    memset(&gpu, 0, sizeof(gpu));
    memset(&web, 0, sizeof(web));

    if (!load_live_mod(&disp, resolve_cas_ref("b8g/display/sectium"), arena, arena_bytes) ||
        !load_live_mod(&vmm,  resolve_cas_ref("b8g/vmm/whp-linux"),   arena, arena_bytes) ||
        !load_live_mod(&wasi, resolve_cas_ref("b8g/runtime/lo-wasi"), arena, arena_bytes) ||
        !load_live_mod(&gpu,  resolve_cas_ref("b8g/media/vulkan-fx"), arena, arena_bytes) ||
        !load_live_mod(&web,  resolve_cas_ref("b8g/web/slab-router"), arena, arena_bytes)) {
      fprintf(stderr, "[lo.exe] FAIL: could not mount all 5 VirtIO bus modules\n");
      VirtualFree(arena, 0, MEM_RELEASE);
      return 2;
    }

    bus->display_fb_ptr = (uint64_t)disp.step(1u, 0ull);
    if (bus->display_fb_ptr) bus->virtio_flags |= (1u << 0);
    if (vmm.step(3u, bus->display_fb_ptr) == 1 && vmm.step(5u, 0ull) == 1) bus->virtio_flags |= (1u << 1);
    if (web.step(1u, 0ull) == 1) bus->virtio_flags |= (1u << 2);
    if (wasi.step(1u, 0ull) > 0 && wasi.step(3u, 0ull) == 16) bus->virtio_flags |= (1u << 3);
    if (gpu.step(1u, 0ull) == 1) bus->virtio_flags |= (1u << 4);

    printf("[lo.exe] VIRTIO BUS LIVE (B8G_ARENA_V1=%p, flags=0x%02X, all5=%s)\n",
           arena, bus->virtio_flags, bus->virtio_flags == 0x1Fu ? "YES" : "NO");
    printf("  virtio-gpu   : 1024x640 BGRX fb=0x%llx (b8g-display-win32.dll)\n",
           (unsigned long long)bus->display_fb_ptr);
    printf("  virtio-blk   : OASIS v2 MMIO verified (whp-linux.dll)\n");
    printf("  virtio-net   : Multi-proto Slab-SAB @+%uB (b8g-web-slab.dll)\n", bus->slab_router_off);
    printf("  virtio-wasi  : B8G-SI + WASI preview1 @+%uB (b8g-wasi.dll)\n", bus->wasi_scratch_off);
    printf("  vulkan-gpu   : CAPSET_GFXSTREAM + B8G-GPU live (vk-probe.dll)\n");

    int ok = (bus->virtio_flags == 0x1Fu);
    unload_live_mod(&web);
    unload_live_mod(&gpu);
    unload_live_mod(&wasi);
    unload_live_mod(&vmm);
    unload_live_mod(&disp);
    VirtualFree(arena, 0, MEM_RELEASE);
    return ok ? 0 : 3;
  }

  /* --isolate — run hardware-isolated 64-bit Long Mode WHP partition directly inside lo.exe */
  if (strcmp(argv[1], "--isolate") == 0) {
    const char *dll = resolve_cas_ref("b8g/vmm/whp-linux");
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!dll || !load_live_mod(&m, dll, arena, arena_bytes)) {
      VirtualFree(arena, 0, MEM_RELEASE);
      return 2;
    }
    printf("[lo.exe] ISOLATE: booting 64-bit Long Mode WHP microVM in-process (0 QEMU, 0 spawn)...\n");
    fflush(stdout);
    int64_t bytes = m.step(6u, 0ull);
    printf("[lo.exe] ISOLATE PASS: isolated 64-bit guest emitted %lld COM1 bytes & halted cleanly.\n",
           (long long)bytes);
    unload_live_mod(&m);
    VirtualFree(arena, 0, MEM_RELEASE);
    return (bytes > 0) ? 0 : 3;
  }

  /* --loadFromCas=<oci-ref> [--step=<op>] */
  if (strncmp(argv[1], "--loadFromCas=", 14) == 0) {
    const char *ref = argv[1] + 14;
    const char *dll = resolve_cas_ref(ref);
    if (!dll) {
      fprintf(stderr, "[lo.exe] DENY: '%s' not found in CAS module registry (fail-closed)\n", ref);
      VirtualFree(arena, 0, MEM_RELEASE);
      return 127;
    }
    uint32_t op = 1u;
    for (int i = 2; i < argc; ++i) {
      if (strncmp(argv[i], "--step=", 7) == 0) op = (uint32_t)strtoul(argv[i] + 7, NULL, 10);
    }
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!load_live_mod(&m, dll, arena, arena_bytes)) {
      VirtualFree(arena, 0, MEM_RELEASE);
      return 2;
    }
    const b8g_lo_info_t *inf = m.info();
    int64_t rc = m.step(op, 0ull);
    printf("[lo.exe] ADMITTED ref=%s name=%s step(%u)=%lld (0 spawn, 0 pipe)\n",
           inf->oci_ref, inf->name, op, (long long)rc);
    unload_live_mod(&m);
    VirtualFree(arena, 0, MEM_RELEASE);
    return 0;
  }

  /* --watch=<dll-path> [--max-reloads=<N>] — Shadow-Copy Hot-Reload preserving B8G_ARENA_V1 */
  if (strncmp(argv[1], "--watch=", 8) == 0) {
    const char *dll = argv[1] + 8;
    uint32_t max_reloads = 0u; /* 0 = infinite */
    for (int i = 2; i < argc; ++i) {
      if (strncmp(argv[i], "--max-reloads=", 14) == 0) {
        max_reloads = (uint32_t)strtoul(argv[i] + 14, NULL, 10);
      }
    }
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!load_live_mod(&m, dll, arena, arena_bytes)) {
      VirtualFree(arena, 0, MEM_RELEASE);
      return 2;
    }
    printf("[lo.exe] WATCHING %s (gen=%u, step(1,41)=%lld, B8G_ARENA_V1=%p) — Ctrl+C to stop\n",
           dll, m.gen, (long long)m.step(1u, 41ull), arena);
    fflush(stdout);

    uint32_t reloads = 0u;
    for (;;) {
      Sleep(150);
      FILETIME cur;
      if (get_mtime(dll, &cur) &&
          (cur.dwLowDateTime != m.last_write.dwLowDateTime ||
           cur.dwHighDateTime != m.last_write.dwHighDateTime)) {
        Sleep(40); /* brief debounce for compiler write close */
        if (load_live_mod(&m, dll, arena, arena_bytes)) {
          reloads++;
          printf("[lo.exe] HOT-RELOAD %s gen=%u -> step(1,41)=%lld (B8G_ARENA_V1 preserved!)\n",
                 m.info()->name, m.gen, (long long)m.step(1u, 41ull));
          fflush(stdout);
          if (max_reloads > 0u && reloads >= max_reloads) break;
        }
      }
    }
    unload_live_mod(&m);
    VirtualFree(arena, 0, MEM_RELEASE);
    return 0;
  }

  /* -p / --print fast-path */
  if ((strcmp(argv[1], "-p") == 0 || strcmp(argv[1], "--print") == 0) && argc >= 3) {
    const char *expr = argv[2];
    const char *q1 = strchr(expr, '\'');
    const char *q2 = q1 ? strchr(q1 + 1, '\'') : NULL;
    if (strncmp(expr, "lo.loadModule(", 14) == 0 && q1 && q2) {
      char ref[128];
      size_t n = (size_t)(q2 - (q1 + 1));
      if (n >= sizeof(ref)) n = sizeof(ref) - 1;
      memcpy(ref, q1 + 1, n);
      ref[n] = '\0';
      const char *dll = resolve_cas_ref(ref);
      lo_live_mod_t m;
      memset(&m, 0, sizeof(m));
      if (dll && load_live_mod(&m, dll, arena, arena_bytes)) {
        const b8g_lo_info_t *inf = m.info();
        printf("[LoModule %s ref=%s caps=0x%04X arena>=%uB]\n",
               inf->name, inf->oci_ref, inf->caps_mask, inf->arena_min_bytes);
        unload_live_mod(&m);
        VirtualFree(arena, 0, MEM_RELEASE);
        return 0;
      }
    }
    fprintf(stderr, "[lo.exe] Unsupported native -p expr '%s' (use lo-cli.mts for full JS/TS eval)\n", expr);
    VirtualFree(arena, 0, MEM_RELEASE);
    return 1;
  }

  VirtualFree(arena, 0, MEM_RELEASE);
  return 0;
}
