/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * platform-dl.h - Minimal OS dynamic library & host-symbol lookup.
 *
 * Isolates Win32 (`LoadLibraryA`/`GetProcAddress`) and POSIX (`dlopen`/`dlsym`)
 * so the outer `b8g-abi-node.c` entrypoint stays platform-agnostic.
 */
#ifndef B8G_NODEJS_SRC_PLATFORM_DL_H
#define B8G_NODEJS_SRC_PLATFORM_DL_H

#include <stddef.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HMODULE b8g_lib_t;

static inline b8g_lib_t b8g_lib_open(const char *path) {
  return LoadLibraryA(path);
}

static inline void *b8g_lib_sym_data(b8g_lib_t lib, const char *name) {
  FARPROC p = GetProcAddress(lib, name);
  void *out = NULL;
  memcpy(&out, &p, sizeof(out));
  return out;
}

static inline FARPROC b8g_host_sym(const char *name) {
  return GetProcAddress(GetModuleHandleA(NULL), name);
}
#else
#include <dlfcn.h>
typedef void *b8g_lib_t;

static inline b8g_lib_t b8g_lib_open(const char *path) {
  return dlopen(path, RTLD_NOW | RTLD_LOCAL);
}

static inline void *b8g_lib_sym_data(b8g_lib_t lib, const char *name) {
  return dlsym(lib, name);
}

static inline void *b8g_host_sym(const char *name) {
  return dlsym(RTLD_DEFAULT, name);
}
#endif

#endif /* B8G_NODEJS_SRC_PLATFORM_DL_H */
