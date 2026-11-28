/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/host-util.h - Shared C11 host utilities for b8g-cc & holo-compiler.
 */
#pragma once

#include "b8g-prelude.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <direct.h>
#include <io.h>
#define HOST_SEP '\\'
#define HOST_SEP_STR "\\"
static inline bool host_exists(const char *p) { return _access(p, 0) == 0; }
static inline const char *host_exe_ext(void) { return ".exe"; }
static inline const char *host_cmd_open(void) { return "\""; }
static inline const char *host_cmd_close(void) { return "\""; }
#else
#include <unistd.h>
#define HOST_SEP '/'
#define HOST_SEP_STR "/"
static inline bool host_exists(const char *p) { return access(p, F_OK) == 0; }
static inline const char *host_exe_ext(void) { return ""; }
static inline const char *host_cmd_open(void) { return ""; }
static inline const char *host_cmd_close(void) { return ""; }
#endif

enum {
  HOST_PATH_CAP = 512,
  HOST_PROBE_CAP = 600,
  HOST_MAX_TEXT_FILE = 2 * 1024 * 1024
};

static inline bool host_has_suffix(const char *s, const char *suf) {
  size_t ls = strlen(s), lf = strlen(suf);
  return ls >= lf && strcmp(s + ls - lf, suf) == 0;
}

static inline char *host_read_text_file(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long sz = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (sz <= 0 || sz > HOST_MAX_TEXT_FILE) {
    fclose(f);
    return NULL;
  }
  char *buf = (char *)malloc((size_t)sz + 1u);
  if (!buf) {
    fclose(f);
    return NULL;
  }
  size_t rd = fread(buf, 1u, (size_t)sz, f);
  buf[rd] = '\0';
  fclose(f);
  return buf;
}

static inline bool host_walk_up_for_root(const char *start_dir, char *buf, size_t cap) {
  char cur[HOST_PATH_CAP];
  snprintf(cur, sizeof(cur), "%s", start_dir);
  char probe[HOST_PROBE_CAP];
  for (;;) {
    snprintf(probe, sizeof(probe), "%s%skernel%sb8g-abi.h", cur, HOST_SEP_STR, HOST_SEP_STR);
    if (host_exists(probe)) {
      snprintf(buf, cap, "%s", cur);
      return true;
    }
    char *slash = strrchr(cur, HOST_SEP);
#if defined(_WIN32)
    char *fslash = strrchr(cur, '/');
    if (fslash > slash) slash = fslash;
#endif
    if (slash == NULL || slash == cur || (slash - cur == 2 && cur[1] == ':')) {
      return false;
    }
    *slash = '\0';
  }
}

/* Walks up from cwd (or executable location) until `<dir>/kernel/b8g-abi.h` exists. */
static inline void host_discover_root(char *buf, size_t cap) {
  const char *env_root = getenv("HOLO_B8G_ROOT");
  if (env_root != NULL && env_root[0] != '\0') {
    snprintf(buf, cap, "%s", env_root);
    return;
  }
  char cur[HOST_PATH_CAP];
#if defined(_WIN32)
  if (_getcwd(cur, (int)sizeof(cur)) != NULL && host_walk_up_for_root(cur, buf, cap)) {
    return;
  }
  if (GetModuleFileNameA(NULL, cur, (DWORD)sizeof(cur)) > 0 &&
      host_walk_up_for_root(cur, buf, cap)) {
    return;
  }
#else
  if (getcwd(cur, sizeof(cur)) != NULL && host_walk_up_for_root(cur, buf, cap)) {
    return;
  }
#endif
  snprintf(buf, cap, ".");
}

