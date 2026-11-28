/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * node_abi_lo.c - Minimal in-process Node-API (N-API) host shim for just-js/lo.
 */
#include "node_abi_lo.h"
#include "../../nodejs/src/platform-dl.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#if defined(_WIN32)
#define B8G_NAPI_EXPORT __declspec(dllexport)
#else
#define B8G_NAPI_EXPORT __attribute__((visibility("default")))
#endif

enum {
  B8G_NODE_ABI_MAX_MODULES = 16,
  B8G_NODE_ABI_MAX_EXPORTS = 64,
  B8G_NODE_ABI_MAX_VALUES = 256,
  B8G_NODE_ABI_MAX_NAME = 128,
  B8G_NODE_ABI_MAX_STR = 256,
  B8G_NODE_ABI_MAX_ARGS = 8
};

typedef struct napi_env__ *napi_env;
typedef struct napi_value__ *napi_value;
typedef struct napi_callback_info__ *napi_callback_info;

typedef enum {
  napi_ok = 0,
  napi_invalid_arg = 1,
  napi_object_expected = 2,
  napi_string_expected = 3,
  napi_name_expected = 4,
  napi_function_expected = 5,
  napi_number_expected = 6,
  napi_generic_failure = 9
} napi_status;

typedef napi_value (*napi_callback)(napi_env env, napi_callback_info info);
typedef napi_value (*napi_addon_register_func)(napi_env env,
                                               napi_value exports);

typedef struct napi_module {
  int nm_version;
  unsigned int nm_flags;
  const char *nm_filename;
  napi_addon_register_func nm_register_func;
  const char *nm_modname;
  void *nm_priv;
  void *reserved[4];
} napi_module;

typedef enum {
  b8g_val_undefined = 0,
  b8g_val_object = 1,
  b8g_val_function = 2,
  b8g_val_double = 3,
  b8g_val_string = 4
} b8g_val_kind_t;

struct napi_value__ {
  b8g_val_kind_t kind;
  double num;
  napi_callback cb;
  void *data;
  char str[B8G_NODE_ABI_MAX_STR];
  size_t str_len;
};

typedef struct {
  char name[B8G_NODE_ABI_MAX_NAME];
  napi_callback cb;
  void *data;
} b8g_export_entry_t;

struct napi_env__ {
  int in_use;
  b8g_lib_t lib;
  struct napi_value__ values[B8G_NODE_ABI_MAX_VALUES];
  size_t value_count;
  struct napi_value__ exports_obj;
  b8g_export_entry_t exports[B8G_NODE_ABI_MAX_EXPORTS];
  int32_t export_count;
};

struct napi_callback_info__ {
  size_t argc;
  napi_value argv[B8G_NODE_ABI_MAX_ARGS];
  napi_value this_arg;
  void *data;
};

static struct napi_env__ g_modules[B8G_NODE_ABI_MAX_MODULES];
static napi_addon_register_func g_pending_register = NULL;

static void *b8g_dl_sym(b8g_lib_t lib, const char *name) {
  return b8g_lib_sym_data(lib, name);
}

static void b8g_dl_close(b8g_lib_t lib) {
  if (lib == NULL) {
    return;
  }
#if defined(_WIN32)
  FreeLibrary(lib);
#else
  dlclose(lib);
#endif
}

static struct napi_env__ *b8g_get_slot(int32_t handle) {
  if (handle < 1 || handle > B8G_NODE_ABI_MAX_MODULES) {
    return NULL;
  }
  struct napi_env__ *slot = &g_modules[handle - 1];
  if (!slot->in_use) {
    return NULL;
  }
  return slot;
}

static napi_value b8g_alloc_value(napi_env env, b8g_val_kind_t kind) {
  if (env == NULL || env->value_count >= (size_t)B8G_NODE_ABI_MAX_VALUES) {
    return NULL;
  }
  struct napi_value__ *val = &env->values[env->value_count++];
  memset(val, 0, sizeof(*val));
  val->kind = kind;
  return val;
}

static void b8g_copy_cstr(char *dst, size_t dst_cap, const char *src,
                          size_t src_len) {
  if (dst_cap == 0) {
    return;
  }
  size_t n = src_len;
  if (n >= dst_cap) {
    n = dst_cap - 1;
  }
  if (n > 0 && src != NULL) {
    memcpy(dst, src, n);
  }
  dst[n] = '\0';
}

/* -------------------------------------------------------------------------
 * Minimal Embedded N-API Shim Environment
 * ------------------------------------------------------------------------- */

B8G_NAPI_EXPORT void napi_module_register(napi_module *mod) {
  if (mod != NULL) {
    g_pending_register = mod->nm_register_func;
  }
}

B8G_NAPI_EXPORT napi_status napi_create_function(napi_env env,
                                                 const char *utf8name,
                                                 size_t length,
                                                 napi_callback cb, void *data,
                                                 napi_value *result) {
  if (env == NULL || cb == NULL || result == NULL) {
    return napi_invalid_arg;
  }
  napi_value val = b8g_alloc_value(env, b8g_val_function);
  if (val == NULL) {
    return napi_generic_failure;
  }
  val->cb = cb;
  val->data = data;
  if (utf8name != NULL) {
    size_t len = (length == (size_t)-1) ? strlen(utf8name) : length;
    b8g_copy_cstr(val->str, sizeof(val->str), utf8name, len);
    val->str_len = strlen(val->str);
  }
  *result = val;
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_set_named_property(napi_env env,
                                                    napi_value object,
                                                    const char *utf8name,
                                                    napi_value value) {
  if (env == NULL || object == NULL || utf8name == NULL || value == NULL) {
    return napi_invalid_arg;
  }
  if (object->kind != b8g_val_object) {
    return napi_object_expected;
  }
  if (object != &env->exports_obj || value->kind != b8g_val_function) {
    return napi_ok;
  }

  for (int32_t i = 0; i < env->export_count; ++i) {
    if (strcmp(env->exports[i].name, utf8name) == 0) {
      env->exports[i].cb = value->cb;
      env->exports[i].data = value->data;
      return napi_ok;
    }
  }

  if (env->export_count >= B8G_NODE_ABI_MAX_EXPORTS) {
    return napi_generic_failure;
  }

  b8g_export_entry_t *entry = &env->exports[env->export_count++];
  b8g_copy_cstr(entry->name, sizeof(entry->name), utf8name, strlen(utf8name));
  entry->cb = value->cb;
  entry->data = value->data;
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_get_cb_info(napi_env env,
                                             napi_callback_info cbinfo,
                                             size_t *argc, napi_value *argv,
                                             napi_value *this_arg,
                                             void **data) {
  if (env == NULL || cbinfo == NULL) {
    return napi_invalid_arg;
  }
  if (argc != NULL) {
    size_t requested = *argc;
    size_t to_copy = requested < cbinfo->argc ? requested : cbinfo->argc;
    if (argv != NULL) {
      for (size_t i = 0; i < to_copy; ++i) {
        argv[i] = cbinfo->argv[i];
      }
      for (size_t i = to_copy; i < requested; ++i) {
        argv[i] = NULL;
      }
    }
    *argc = cbinfo->argc;
  }
  if (this_arg != NULL) {
    *this_arg = cbinfo->this_arg;
  }
  if (data != NULL) {
    *data = cbinfo->data;
  }
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_get_value_double(napi_env env,
                                                  napi_value value,
                                                  double *result) {
  if (env == NULL || value == NULL || result == NULL) {
    return napi_invalid_arg;
  }
  if (value->kind != b8g_val_double) {
    return napi_number_expected;
  }
  *result = value->num;
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_create_double(napi_env env, double value,
                                               napi_value *result) {
  if (env == NULL || result == NULL) {
    return napi_invalid_arg;
  }
  napi_value val = b8g_alloc_value(env, b8g_val_double);
  if (val == NULL) {
    return napi_generic_failure;
  }
  val->num = value;
  *result = val;
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_get_value_string_utf8(napi_env env,
                                                       napi_value value,
                                                       char *buf,
                                                       size_t bufsize,
                                                       size_t *result) {
  if (env == NULL || value == NULL) {
    return napi_invalid_arg;
  }
  if (value->kind != b8g_val_string) {
    return napi_string_expected;
  }
  if (buf == NULL) {
    if (result != NULL) {
      *result = value->str_len;
    }
    return napi_ok;
  }
  size_t copied = 0;
  if (bufsize > 0) {
    copied = value->str_len < (bufsize - 1) ? value->str_len : (bufsize - 1);
    if (copied > 0) {
      memcpy(buf, value->str, copied);
    }
    buf[copied] = '\0';
  }
  if (result != NULL) {
    *result = copied;
  }
  return napi_ok;
}

B8G_NAPI_EXPORT napi_status napi_create_string_utf8(napi_env env,
                                                    const char *str,
                                                    size_t length,
                                                    napi_value *result) {
  if (env == NULL || str == NULL || result == NULL) {
    return napi_invalid_arg;
  }
  napi_value val = b8g_alloc_value(env, b8g_val_string);
  if (val == NULL) {
    return napi_generic_failure;
  }
  size_t len = (length == (size_t)-1) ? strlen(str) : length;
  b8g_copy_cstr(val->str, sizeof(val->str), str, len);
  val->str_len = strlen(val->str);
  *result = val;
  return napi_ok;
}

/* -------------------------------------------------------------------------
 * Public lo/node-abi C11 API
 * ------------------------------------------------------------------------- */

int32_t b8g_node_abi_load_module(const char *path) {
  if (path == NULL || path[0] == '\0') {
    return -1;
  }

  int32_t free_idx = -1;
  for (int32_t i = 0; i < B8G_NODE_ABI_MAX_MODULES; ++i) {
    if (!g_modules[i].in_use) {
      free_idx = i;
      break;
    }
  }
  if (free_idx < 0) {
    return -1;
  }

  g_pending_register = NULL;
  b8g_lib_t lib = b8g_lib_open(path);
  if (lib == NULL) {
    g_pending_register = NULL;
    return -1;
  }

  struct napi_env__ *slot = &g_modules[free_idx];
  memset(slot, 0, sizeof(*slot));
  slot->in_use = 1;
  slot->lib = lib;
  slot->exports_obj.kind = b8g_val_object;

  napi_addon_register_func reg_fn = NULL;
  void *sym = b8g_dl_sym(lib, "napi_register_module_v1");
  if (sym != NULL) {
    memcpy(&reg_fn, &sym, sizeof(reg_fn));
  } else if (g_pending_register != NULL) {
    reg_fn = g_pending_register;
  }
  g_pending_register = NULL;

  if (reg_fn != NULL) {
    (void)reg_fn(slot, &slot->exports_obj);
  }

  return free_idx + 1;
}

int32_t b8g_node_abi_export_count(int32_t handle) {
  struct napi_env__ *slot = b8g_get_slot(handle);
  if (slot == NULL) {
    return -1;
  }
  return slot->export_count;
}

double b8g_node_abi_call_f64(int32_t handle, const char *fn_name, double a0,
                             double a1) {
  struct napi_env__ *slot = b8g_get_slot(handle);
  if (slot == NULL || fn_name == NULL) {
    return 0.0;
  }

  b8g_export_entry_t *entry = NULL;
  for (int32_t i = 0; i < slot->export_count; ++i) {
    if (strcmp(slot->exports[i].name, fn_name) == 0) {
      entry = &slot->exports[i];
      break;
    }
  }
  if (entry == NULL || entry->cb == NULL) {
    return 0.0;
  }

  size_t saved_value_count = slot->value_count;
  napi_value v0 = b8g_alloc_value(slot, b8g_val_double);
  napi_value v1 = b8g_alloc_value(slot, b8g_val_double);
  if (v0 == NULL || v1 == NULL) {
    slot->value_count = saved_value_count;
    return 0.0;
  }
  v0->num = a0;
  v1->num = a1;

  struct napi_callback_info__ info;
  memset(&info, 0, sizeof(info));
  info.argc = 2;
  info.argv[0] = v0;
  info.argv[1] = v1;
  info.this_arg = &slot->exports_obj;
  info.data = entry->data;

  napi_value ret = entry->cb(slot, &info);
  double result = 0.0;
  if (ret != NULL && ret->kind == b8g_val_double) {
    result = ret->num;
  }

  slot->value_count = saved_value_count;
  return result;
}

int32_t b8g_node_abi_has_symbol(int32_t handle, const char *sym_name) {
  struct napi_env__ *slot = b8g_get_slot(handle);
  if (slot == NULL || sym_name == NULL || sym_name[0] == '\0') {
    return 0;
  }
  return b8g_dl_sym(slot->lib, sym_name) != NULL ? 1 : 0;
}

void b8g_node_abi_unload_module(int32_t handle) {
  struct napi_env__ *slot = b8g_get_slot(handle);
  if (slot == NULL) {
    return;
  }
  b8g_dl_close(slot->lib);
  memset(slot, 0, sizeof(*slot));
}
