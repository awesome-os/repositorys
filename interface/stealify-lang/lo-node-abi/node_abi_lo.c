/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * node_abi_lo.c - Compact in-process Node-API (N-API) host shim for just-js/lo.
 */
#include "node_abi_lo.h"
#include "b8g-abi.h"
#include "../../nodejs/src/platform-dl.h"

enum {
  NAPI_MAX_MODS = 16, NAPI_MAX_EXPORTS = 64, NAPI_MAX_VALS = 256,
  NAPI_MAX_NAME = 128, NAPI_MAX_STR = 256, NAPI_MAX_ARGS = 8
};

typedef struct napi_env__ *napi_env;
typedef struct napi_value__ *napi_value;
typedef struct napi_callback_info__ *napi_callback_info;
typedef enum { napi_ok = 0, napi_invalid_arg = 1, napi_object_expected = 2,
               napi_string_expected = 3, napi_number_expected = 6, napi_generic_failure = 9 } napi_status;
typedef napi_value (*napi_callback)(napi_env, napi_callback_info);
typedef napi_value (*napi_addon_register_func)(napi_env, napi_value);
typedef struct { int nm_version; unsigned int nm_flags; const char *nm_filename;
                 napi_addon_register_func nm_register_func; const char *nm_modname;
                 void *nm_priv; void *reserved[4]; } napi_module;
typedef enum { VAL_UNDEF = 0, VAL_OBJ, VAL_FN, VAL_NUM, VAL_STR } val_kind_t;

struct napi_value__ { val_kind_t kind; double num; napi_callback cb; void *data; char str[NAPI_MAX_STR]; size_t len; };
typedef struct { char name[NAPI_MAX_NAME]; napi_callback cb; void *data; } export_t;
struct napi_env__ {
  int in_use; b8g_lib_t lib;
  struct napi_value__ vals[NAPI_MAX_VALS]; size_t val_count;
  struct napi_value__ exports_obj;
  export_t exports[NAPI_MAX_EXPORTS]; int32_t export_count;
};
struct napi_callback_info__ { size_t argc; napi_value argv[NAPI_MAX_ARGS]; napi_value self; void *data; };

static struct napi_env__ g_mods[NAPI_MAX_MODS];
static napi_addon_register_func g_pending_reg = NULL;

static struct napi_env__ *get_slot(int32_t h) {
  return (h >= 1 && h <= NAPI_MAX_MODS && g_mods[h - 1].in_use) ? &g_mods[h - 1] : NULL;
}

static napi_value alloc_val(napi_env env, val_kind_t kind) {
  if (!env || env->val_count >= (size_t)NAPI_MAX_VALS) return NULL;
  struct napi_value__ *v = &env->vals[env->val_count++];
  memset(v, 0, sizeof(*v));
  v->kind = kind;
  return v;
}

static void copy_str(char *dst, size_t cap, const char *src, size_t len) {
  if (!cap) return;
  size_t n = (len >= cap) ? (cap - 1u) : len;
  if (n && src) memcpy(dst, src, n);
  dst[n] = '\0';
}

/* ---- Minimal Embedded N-API Shim ---- */

COMPONENT_EXPORT void napi_module_register(napi_module *m) {
  if (m) g_pending_reg = m->nm_register_func;
}

COMPONENT_EXPORT napi_status napi_create_function(napi_env env, const char *name, size_t len,
                                                  napi_callback cb, void *data, napi_value *out) {
  if (!env || !cb || !out) return napi_invalid_arg;
  napi_value v = alloc_val(env, VAL_FN);
  if (!v) return napi_generic_failure;
  v->cb = cb; v->data = data;
  if (name) { copy_str(v->str, sizeof(v->str), name, len == (size_t)-1 ? strlen(name) : len); v->len = strlen(v->str); }
  *out = v;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_set_named_property(napi_env env, napi_value obj,
                                                     const char *name, napi_value val) {
  if (!env || !obj || !name || !val) return napi_invalid_arg;
  if (obj->kind != VAL_OBJ) return napi_object_expected;
  if (obj != &env->exports_obj || val->kind != VAL_FN) return napi_ok;
  for (int32_t i = 0; i < env->export_count; ++i) {
    if (strcmp(env->exports[i].name, name) == 0) {
      env->exports[i].cb = val->cb; env->exports[i].data = val->data;
      return napi_ok;
    }
  }
  if (env->export_count >= NAPI_MAX_EXPORTS) return napi_generic_failure;
  export_t *e = &env->exports[env->export_count++];
  copy_str(e->name, sizeof(e->name), name, strlen(name));
  e->cb = val->cb; e->data = val->data;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_get_cb_info(napi_env env, napi_callback_info info, size_t *argc,
                                              napi_value *argv, napi_value *self, void **data) {
  if (!env || !info) return napi_invalid_arg;
  if (argc) {
    size_t req = *argc, n = req < info->argc ? req : info->argc;
    if (argv) {
      for (size_t i = 0; i < n; ++i) argv[i] = info->argv[i];
      for (size_t i = n; i < req; ++i) argv[i] = NULL;
    }
    *argc = info->argc;
  }
  if (self) *self = info->self;
  if (data) *data = info->data;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_get_value_double(napi_env env, napi_value val, double *out) {
  if (!env || !val || !out) return napi_invalid_arg;
  if (val->kind != VAL_NUM) return napi_number_expected;
  *out = val->num;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_create_double(napi_env env, double num, napi_value *out) {
  if (!env || !out) return napi_invalid_arg;
  napi_value v = alloc_val(env, VAL_NUM);
  if (!v) return napi_generic_failure;
  v->num = num; *out = v;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_get_value_string_utf8(napi_env env, napi_value val, char *buf,
                                                        size_t cap, size_t *out) {
  if (!env || !val) return napi_invalid_arg;
  if (val->kind != VAL_STR) return napi_string_expected;
  if (!buf) { if (out) *out = val->len; return napi_ok; }
  size_t n = cap ? (val->len < cap - 1u ? val->len : cap - 1u) : 0u;
  if (cap) { if (n) memcpy(buf, val->str, n); buf[n] = '\0'; }
  if (out) *out = n;
  return napi_ok;
}

COMPONENT_EXPORT napi_status napi_create_string_utf8(napi_env env, const char *s, size_t len,
                                                     napi_value *out) {
  if (!env || !s || !out) return napi_invalid_arg;
  napi_value v = alloc_val(env, VAL_STR);
  if (!v) return napi_generic_failure;
  copy_str(v->str, sizeof(v->str), s, len == (size_t)-1 ? strlen(s) : len);
  v->len = strlen(v->str); *out = v;
  return napi_ok;
}

/* ---- Public lo/node-abi C11 API ---- */

int32_t b8g_node_abi_load_module(const char *path) {
  if (!path || !path[0]) return -1;
  int32_t idx = -1;
  for (int32_t i = 0; i < NAPI_MAX_MODS && idx < 0; ++i) if (!g_mods[i].in_use) idx = i;
  if (idx < 0) return -1;

  g_pending_reg = NULL;
  b8g_lib_t lib = b8g_lib_open(path);
  if (!lib) { g_pending_reg = NULL; return -1; }

  struct napi_env__ *s = &g_mods[idx];
  memset(s, 0, sizeof(*s));
  s->in_use = 1; s->lib = lib; s->exports_obj.kind = VAL_OBJ;

  napi_addon_register_func reg = g_pending_reg;
  void *sym = b8g_lib_sym_data(lib, "napi_register_module_v1");
  if (sym) memcpy(&reg, &sym, sizeof(reg));
  g_pending_reg = NULL;
  if (reg) (void)reg(s, &s->exports_obj);
  return idx + 1;
}

int32_t b8g_node_abi_export_count(int32_t h) {
  struct napi_env__ *s = get_slot(h);
  return s ? s->export_count : -1;
}

double b8g_node_abi_call_f64(int32_t h, const char *fn, double a0, double a1) {
  struct napi_env__ *s = get_slot(h);
  if (!s || !fn) return 0.0;
  export_t *e = NULL;
  for (int32_t i = 0; i < s->export_count && !e; ++i) {
    if (strcmp(s->exports[i].name, fn) == 0) e = &s->exports[i];
  }
  if (!e || !e->cb) return 0.0;

  size_t saved = s->val_count;
  napi_value v0 = alloc_val(s, VAL_NUM), v1 = alloc_val(s, VAL_NUM);
  if (!v0 || !v1) { s->val_count = saved; return 0.0; }
  v0->num = a0; v1->num = a1;

  struct napi_callback_info__ info = { 2u, { v0, v1, NULL, NULL, NULL, NULL, NULL, NULL }, &s->exports_obj, e->data };
  napi_value ret = e->cb(s, &info);
  double out = (ret && ret->kind == VAL_NUM) ? ret->num : 0.0;
  s->val_count = saved;
  return out;
}

int32_t b8g_node_abi_has_symbol(int32_t h, const char *sym) {
  struct napi_env__ *s = get_slot(h);
  return (s && sym && sym[0] && b8g_lib_sym_data(s->lib, sym) != NULL) ? 1 : 0;
}

void b8g_node_abi_unload_module(int32_t h) {
  struct napi_env__ *s = get_slot(h);
  if (!s) return;
#if defined(_WIN32)
  FreeLibrary(s->lib);
#else
  dlclose(s->lib);
#endif
  memset(s, 0, sizeof(*s));
}
