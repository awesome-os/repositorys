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

/* Canonical 4-symbol module contract */
typedef const b8g_lo_info_t *(*b8g_mod_info_fn)(void);
typedef int32_t (*b8g_mod_init_fn)(void *arena_ptr, uint64_t arena_bytes);
typedef int64_t (*b8g_mod_step_fn)(uint32_t op, uint64_t arg);
typedef void    (*b8g_mod_close_fn)(void);
