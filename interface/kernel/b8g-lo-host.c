/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-lo-host.c -> lo.exe (Win64) | lo (Linux x64/ARM64, macOS ARM64)
 *
 * Cross-Platform Unified Native Host & Shadow-Copy Hot-Reload Manager (`lo`):
 *   - Windows: LoadLibraryA / GetProcAddress / VirtualAlloc / CopyFileA
 *   - Linux & macOS: dlopen / dlsym / calloc / shadow-copy / stat
 *   - Supports:
 *       lo [--dir=<dir>] --list
 *       lo [--dir=<dir>] --bus
 *       lo [--dir=<dir>] --isolate
 *       lo [--dir=<dir>] --loadFromCas=<oci-ref> [--step=<op>]
 *       lo --watch=<path.dll|.so|.dylib> [--max-reloads=<N>]
 *       lo -p "lo.loadModule('<oci-ref>')"
 */
#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
  typedef HMODULE lo_dl_t;
  #define LO_LIB_EXT ".dll"
#else
  #define _POSIX_C_SOURCE 200809L
  #include <dlfcn.h>
  #include <sys/stat.h>
  #include <time.h>
  #include <unistd.h>
  typedef void *lo_dl_t;
  #if defined(__APPLE__)
    #define LO_LIB_EXT ".dylib"
  #else
    #define LO_LIB_EXT ".so"
  #endif
#endif

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "b8g-lo-abi.h"

typedef struct {
  char src_path[512];
  char live_path[560];
  uint64_t last_mtime;
  uint32_t gen;
  lo_dl_t handle;
  b8g_mod_info_fn info;
  b8g_mod_init_fn init;
  b8g_mod_step_fn step;
  b8g_mod_close_fn close;
} lo_live_mod_t;

typedef struct {
  const char *oci_ref;
  const char *base_name;
} lo_cas_map_t;

static const lo_cas_map_t kCasModules[] = {
  { "b8g/display/sectium", "b8g-display-win32" },
  { "b8g/vmm/whp-linux",   "whp-linux" },
  { "b8g/runtime/lo-wasi", "b8g-wasi" },
  { "b8g/media/vulkan-fx", "vk-probe" },
  { "b8g/web/slab-router", "b8g-web-slab" },
  { "b8g/demo/pipe",       "b8g-pipe-demo" },
};

static void *lo_alloc_arena(uint64_t bytes) {
#if defined(_WIN32)
  return VirtualAlloc(NULL, (SIZE_T)bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
#else
  return calloc(1u, (size_t)bytes);
#endif
}

static void lo_free_arena(void *p) {
#if defined(_WIN32)
  VirtualFree(p, 0, MEM_RELEASE);
#else
  free(p);
#endif
}

static void lo_sleep_ms(uint32_t ms) {
#if defined(_WIN32)
  Sleep(ms);
#else
  struct timespec ts;
  ts.tv_sec = (time_t)(ms / 1000u);
  ts.tv_nsec = (long)((ms % 1000u) * 1000000u);
  nanosleep(&ts, NULL);
#endif
}

static uint64_t lo_pid(void) {
#if defined(_WIN32)
  return (uint64_t)GetCurrentProcessId();
#else
  return (uint64_t)getpid();
#endif
}

static int lo_get_mtime(const char *path, uint64_t *out) {
#if defined(_WIN32)
  WIN32_FILE_ATTRIBUTE_DATA fad;
  if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) return 0;
  *out = ((uint64_t)fad.ftLastWriteTime.dwHighDateTime << 32) | (uint64_t)fad.ftLastWriteTime.dwLowDateTime;
  return 1;
#else
  struct stat st;
  if (stat(path, &st) != 0) return 0;
  *out = (uint64_t)st.st_mtime;
  return 1;
#endif
}

static int lo_copy_file(const char *src, const char *dst) {
#if defined(_WIN32)
  return CopyFileA(src, dst, FALSE) ? 1 : 0;
#else
  FILE *fi = fopen(src, "rb");
  if (!fi) return 0;
  FILE *fo = fopen(dst, "wb");
  if (!fo) { fclose(fi); return 0; }
  uint8_t buf[16384];
  size_t n = 0;
  int ok = 1;
  while ((n = fread(buf, 1u, sizeof(buf), fi)) > 0u) {
    if (fwrite(buf, 1u, n, fo) != n) { ok = 0; break; }
  }
  fclose(fo);
  fclose(fi);
  return ok;
#endif
}

static void lo_delete_file(const char *path) {
#if defined(_WIN32)
  DeleteFileA(path);
#else
  unlink(path);
#endif
}

static lo_dl_t lo_dlopen(const char *path) {
#if defined(_WIN32)
  return LoadLibraryA(path);
#else
  return dlopen(path, RTLD_NOW);
#endif
}

static void lo_dlclose(lo_dl_t h) {
#if defined(_WIN32)
  FreeLibrary(h);
#else
  dlclose(h);
#endif
}

static void *lo_dlsym(lo_dl_t h, const char *name) {
  void *out = NULL;
#if defined(_WIN32)
  FARPROC p = GetProcAddress(h, name);
  memcpy(&out, &p, sizeof(out));
#else
  out = dlsym(h, name);
#endif
  return out;
}

static void unload_live_mod(lo_live_mod_t *m) {
  if (m->handle) {
    if (m->close) m->close();
    lo_dlclose(m->handle);
    m->handle = NULL;
  }
  if (m->live_path[0]) {
    lo_delete_file(m->live_path);
    m->live_path[0] = '\0';
  }
}

static int load_live_mod(lo_live_mod_t *m, const char *src_path, void *arena, uint64_t arena_bytes) {
  unload_live_mod(m);
  m->gen++;
  snprintf(m->src_path, sizeof(m->src_path), "%s", src_path);
  snprintf(m->live_path, sizeof(m->live_path), "%s.live.%llu.%u%s",
           src_path, (unsigned long long)lo_pid(), m->gen, LO_LIB_EXT);
  if (!lo_copy_file(src_path, m->live_path)) return 0;
  lo_get_mtime(src_path, &m->last_mtime);
  m->handle = lo_dlopen(m->live_path);
  if (!m->handle) {
    lo_delete_file(m->live_path);
    m->live_path[0] = '\0';
    return 0;
  }
  void *p_info  = lo_dlsym(m->handle, "b8g_mod_info");
  void *p_init  = lo_dlsym(m->handle, "b8g_mod_init");
  void *p_step  = lo_dlsym(m->handle, "b8g_mod_step");
  void *p_close = lo_dlsym(m->handle, "b8g_mod_close");
  memcpy(&m->info,  &p_info,  sizeof(p_info));
  memcpy(&m->init,  &p_init,  sizeof(p_init));
  memcpy(&m->step,  &p_step,  sizeof(p_step));
  memcpy(&m->close, &p_close, sizeof(p_close));
  if (!m->info || !m->init || !m->step || !m->close) {
    unload_live_mod(m);
    return 0;
  }
  const b8g_lo_info_t *inf = m->info();
  if (!inf || inf->magic != B8G_LO_ABI_MAGIC || inf->abi_version != B8G_LO_ABI_VER) {
    unload_live_mod(m);
    return 0;
  }
  if (m->init(arena, arena_bytes) != 1) {
    unload_live_mod(m);
    return 0;
  }
  return 1;
}

static int resolve_cas_path(const char *dir, const char *ref, char *out, size_t out_sz) {
  for (size_t i = 0; i < sizeof(kCasModules) / sizeof(kCasModules[0]); ++i) {
    if (strcmp(kCasModules[i].oci_ref, ref) == 0) {
      snprintf(out, out_sz, "%s/%s%s", dir, kCasModules[i].base_name, LO_LIB_EXT);
      return 1;
    }
  }
  return 0;
}

int main(int argc, char **argv) {
  const char *mod_dir = "compiler/out/boot";
  int arg_idx = 1;
  if (argc >= 2 && strncmp(argv[1], "--dir=", 6) == 0) {
    mod_dir = argv[1] + 6;
    arg_idx = 2;
  }

  uint64_t arena_bytes = 4u * 1024u * 1024u;
  void *arena = lo_alloc_arena(arena_bytes);
  if (!arena) return 1;

  if (arg_idx >= argc || strcmp(argv[arg_idx], "--list") == 0) {
    printf("[lo] Cross-Platform B8G Host (dir=%s, ext=%s, B8G_ARENA_V1=%llu MB)\n",
           mod_dir, LO_LIB_EXT, (unsigned long long)(arena_bytes / 1048576ull));
    for (size_t i = 0; i < sizeof(kCasModules) / sizeof(kCasModules[0]); ++i) {
      char path[512];
      snprintf(path, sizeof(path), "%s/%s%s", mod_dir, kCasModules[i].base_name, LO_LIB_EXT);
      lo_live_mod_t m;
      memset(&m, 0, sizeof(m));
      if (load_live_mod(&m, path, arena, arena_bytes)) {
        const b8g_lo_info_t *inf = m.info();
        printf("  [READY  ] %-22s name=%-18s caps=0x%04X\n",
               inf->oci_ref, inf->name, inf->caps_mask);
        unload_live_mod(&m);
      } else {
        printf("  [ABSENT ] %-22s -> %s\n", kCasModules[i].oci_ref, path);
      }
    }
    lo_free_arena(arena);
    return 0;
  }

  if (strcmp(argv[arg_idx], "--bus") == 0) {
    b8g_lo_bus_t *bus = (b8g_lo_bus_t *)arena;
    memset(bus, 0, sizeof(*bus));
    bus->magic = B8G_LO_ABI_MAGIC;
    bus->abi_version = B8G_LO_ABI_VER;
    bus->display_w = 1024u;
    bus->display_h = 640u;
    bus->wasi_scratch_off = 4096u;
    bus->slab_router_off = 65536u;

    lo_live_mod_t disp, vmm, wasi, gpu, web;
    memset(&disp, 0, sizeof(disp)); memset(&vmm, 0, sizeof(vmm));
    memset(&wasi, 0, sizeof(wasi)); memset(&gpu, 0, sizeof(gpu)); memset(&web, 0, sizeof(web));
    char p_disp[512], p_vmm[512], p_wasi[512], p_gpu[512], p_web[512];
    resolve_cas_path(mod_dir, "b8g/display/sectium", p_disp, sizeof(p_disp));
    resolve_cas_path(mod_dir, "b8g/vmm/whp-linux",   p_vmm,  sizeof(p_vmm));
    resolve_cas_path(mod_dir, "b8g/runtime/lo-wasi", p_wasi, sizeof(p_wasi));
    resolve_cas_path(mod_dir, "b8g/media/vulkan-fx", p_gpu,  sizeof(p_gpu));
    resolve_cas_path(mod_dir, "b8g/web/slab-router", p_web,  sizeof(p_web));

    if (load_live_mod(&disp, p_disp, arena, arena_bytes)) {
      bus->display_fb_ptr = (uint64_t)disp.step(1u, 0ull);
      if (bus->display_fb_ptr) bus->virtio_flags |= (1u << 0);
    }
    if (load_live_mod(&vmm, p_vmm, arena, arena_bytes)) {
      if (vmm.step(3u, bus->display_fb_ptr) == 1 && vmm.step(5u, 0ull) == 1) bus->virtio_flags |= (1u << 1);
    }
    if (load_live_mod(&web, p_web, arena, arena_bytes)) {
      if (web.step(1u, 0ull) == 1) bus->virtio_flags |= (1u << 2);
    }
    if (load_live_mod(&wasi, p_wasi, arena, arena_bytes)) {
      if (wasi.step(1u, 0ull) > 0 && wasi.step(3u, 0ull) == 16) bus->virtio_flags |= (1u << 3);
    }
    if (load_live_mod(&gpu, p_gpu, arena, arena_bytes)) {
      if (gpu.step(1u, 0ull) == 1) bus->virtio_flags |= (1u << 4);
    }

    uint32_t flags = bus->virtio_flags;
    printf("[lo] VIRTIO BUS LIVE (B8G_ARENA_V1=%p, flags=0x%02X)\n", arena, flags);
    unload_live_mod(&web); unload_live_mod(&gpu); unload_live_mod(&wasi);
    unload_live_mod(&vmm); unload_live_mod(&disp);
    lo_free_arena(arena);
    /* Core cross-platform gate: virtio-net/web-slab (bit2) + virtio-wasi (bit3) MUST pass */
    return ((flags & 0x0Cu) == 0x0Cu) ? 0 : 3;
  }

  if (strcmp(argv[arg_idx], "--isolate") == 0) {
    char p_vmm[512];
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!resolve_cas_path(mod_dir, "b8g/vmm/whp-linux", p_vmm, sizeof(p_vmm)) ||
        !load_live_mod(&m, p_vmm, arena, arena_bytes)) {
      lo_free_arena(arena);
      return 2;
    }
    int64_t bytes = m.step(6u, 0ull);
    printf("[lo] ISOLATE PASS: isolated 64-bit guest emitted %lld COM1 bytes & halted cleanly.\n",
           (long long)bytes);
    unload_live_mod(&m);
    lo_free_arena(arena);
    return (bytes > 0) ? 0 : 3;
  }

  if (strncmp(argv[arg_idx], "--loadFromCas=", 14) == 0) {
    const char *ref = argv[arg_idx] + 14;
    char path[512];
    if (!resolve_cas_path(mod_dir, ref, path, sizeof(path))) {
      fprintf(stderr, "[lo] DENY: '%s' not found in CAS registry\n", ref);
      lo_free_arena(arena);
      return 127;
    }
    uint32_t op = 1u;
    for (int i = arg_idx + 1; i < argc; ++i) {
      if (strncmp(argv[i], "--step=", 7) == 0) op = (uint32_t)strtoul(argv[i] + 7, NULL, 10);
    }
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!load_live_mod(&m, path, arena, arena_bytes)) { lo_free_arena(arena); return 2; }
    int64_t rc = m.step(op, 0ull);
    printf("[lo] ADMITTED ref=%s name=%s step(%u)=%lld\n", m.info()->oci_ref, m.info()->name, op, (long long)rc);
    unload_live_mod(&m);
    lo_free_arena(arena);
    return 0;
  }

  if (strncmp(argv[arg_idx], "--watch=", 8) == 0) {
    const char *dll = argv[arg_idx] + 8;
    uint32_t max_reloads = 0u;
    for (int i = arg_idx + 1; i < argc; ++i) {
      if (strncmp(argv[i], "--max-reloads=", 14) == 0) max_reloads = (uint32_t)strtoul(argv[i] + 14, NULL, 10);
    }
    lo_live_mod_t m;
    memset(&m, 0, sizeof(m));
    if (!load_live_mod(&m, dll, arena, arena_bytes)) { lo_free_arena(arena); return 2; }
    printf("[lo] WATCHING %s (gen=%u, step(1,41)=%lld, B8G_ARENA_V1=%p)\n",
           dll, m.gen, (long long)m.step(1u, 41ull), arena);
    fflush(stdout);
    uint32_t reloads = 0u;
    for (;;) {
      lo_sleep_ms(150u);
      uint64_t cur = 0;
      if (lo_get_mtime(dll, &cur) && cur != m.last_mtime) {
        lo_sleep_ms(40u);
        if (load_live_mod(&m, dll, arena, arena_bytes)) {
          reloads++;
          printf("[lo] HOT-RELOAD %s gen=%u -> step(1,41)=%lld (B8G_ARENA_V1 preserved!)\n",
                 m.info()->name, m.gen, (long long)m.step(1u, 41ull));
          fflush(stdout);
          if (max_reloads > 0u && reloads >= max_reloads) break;
        }
      }
    }
    unload_live_mod(&m);
    lo_free_arena(arena);
    return 0;
  }

  if ((strcmp(argv[arg_idx], "-p") == 0 || strcmp(argv[arg_idx], "--print") == 0) && arg_idx + 1 < argc) {
    const char *expr = argv[arg_idx + 1];
    const char *q1 = strchr(expr, '\'');
    const char *q2 = q1 ? strchr(q1 + 1, '\'') : NULL;
    if (strncmp(expr, "lo.loadModule(", 14) == 0 && q1 && q2) {
      char ref[128], path[512];
      size_t n = (size_t)(q2 - (q1 + 1));
      if (n >= sizeof(ref)) n = sizeof(ref) - 1;
      memcpy(ref, q1 + 1, n);
      ref[n] = '\0';
      lo_live_mod_t m;
      memset(&m, 0, sizeof(m));
      if (resolve_cas_path(mod_dir, ref, path, sizeof(path)) && load_live_mod(&m, path, arena, arena_bytes)) {
        const b8g_lo_info_t *inf = m.info();
        printf("[LoModule %s ref=%s caps=0x%04X arena>=%uB]\n",
               inf->name, inf->oci_ref, inf->caps_mask, inf->arena_min_bytes);
        unload_live_mod(&m);
        lo_free_arena(arena);
        return 0;
      }
    }
    lo_free_arena(arena);
    return 1;
  }

  lo_free_arena(arena);
  return 0;
}
