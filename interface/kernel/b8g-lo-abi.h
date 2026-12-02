/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-lo-abi.h
 *
 * Universal 4-symbol C11 ABI for `lo` / `inmem-linker` / `stealifylang`
 * dynamically loadable in-RAM modules (.dll / .so / .b8g slab).
 *
 * Compile any B8G C11 module with `-DB8G_SHARED -shared` to emit a loadable
 * library, or without `-DB8G_SHARED` to emit a standalone CLI executable.
 */
#pragma once
#include <stdint.h>

#define B8G_LO_ABI_MAGIC 0x33564742u /* "BGV3" */
#define B8G_LO_ABI_VER   1u

#if defined(_WIN32)
  #if defined(B8G_SHARED)
    #define B8G_LO_EXPORT __declspec(dllexport)
  #else
    #define B8G_LO_EXPORT
  #endif
#else
  #define B8G_LO_EXPORT __attribute__((visibility("default")))
#endif

typedef struct {
  uint32_t magic;
  uint32_t abi_version;
  uint32_t caps_mask;
  uint32_t arena_min_bytes;
  const char *name;
  const char *oci_ref;
} b8g_lo_info_t;

/* Shared VirtIO Bus Directory at offset 0 of B8G_ARENA_V1 (64B-aligned) */
typedef struct {
  uint32_t magic;            /* B8G_LO_ABI_MAGIC */
  uint32_t abi_version;      /* B8G_LO_ABI_VER */
  uint64_t display_fb_ptr;   /* virtio-gpu: raw 1024x640 BGRX framebuffer ptr */
  uint32_t display_w;
  uint32_t display_h;
  uint32_t virtio_flags;     /* bit0=gpu, bit1=blk, bit2=net/slab, bit3=wasi, bit4=vulkan */
  uint32_t slab_router_off;  /* offset of b8g_web_slab_t inside B8G_ARENA_V1 */
  uint32_t wasi_scratch_off; /* offset of WASI/B8G-SI scratch inside B8G_ARENA_V1 */
  uint32_t reserved[7];
} b8g_lo_bus_t;

/* Canonical 4-symbol module contract */
typedef const b8g_lo_info_t *(*b8g_mod_info_fn)(void);
typedef int32_t (*b8g_mod_init_fn)(void *arena_ptr, uint64_t arena_bytes);
typedef int64_t (*b8g_mod_step_fn)(uint32_t op, uint64_t arg);
typedef void    (*b8g_mod_close_fn)(void);
