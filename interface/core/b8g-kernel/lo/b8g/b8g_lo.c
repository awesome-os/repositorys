/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g_lo.c - Pure C11 implementation of the just-js/lo B8G Component ABI v2 host.
 *
 * Compiles cleanly under:
 *   -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror
 */
#include "b8g_lo.h"
#include "b8g-abi.h"
#include "../../nodejs/src/platform-dl.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
  B8G_LO_MAX_MODULES = 16,
  B8G_LO_MAX_METHODS = 64,
  B8G_LO_MAX_ARGS = 8,
  B8G_LO_SYM_NAME_CAP = 256,
  B8G_LO_METHOD_NAME_CAP = 128
};

typedef void *(*b8g_lo_register_fn)(void);

typedef enum b8g_lo_val_kind {
  B8G_LO_VAL_NONE = 0,
  B8G_LO_VAL_F64 = 1,
  B8G_LO_VAL_STR = 2
} b8g_lo_val_kind_t;

typedef struct b8g_lo_arg {
  b8g_lo_val_kind_t kind;
  double f64_val;
  const char *str_val;
  size_t str_len;
} b8g_lo_arg_t;

struct component_args {
  int argc;
  b8g_lo_arg_t argv[B8G_LO_MAX_ARGS];
  double result_f64;
  bool has_error;
};

struct component_env {
  int32_t slot;
};

typedef struct b8g_lo_method {
  char name[B8G_LO_METHOD_NAME_CAP];
  component_callback_fn slow_fn;
  void *fast_fn;
  component_type_t return_type;
  uint8_t param_count;
} b8g_lo_method_t;

struct component_module {
  bool in_use;
  b8g_lib_t lib;
  b8g_lo_method_t methods[B8G_LO_MAX_METHODS];
  int32_t method_count;
};

static struct component_module g_modules[B8G_LO_MAX_MODULES];
static struct component_env g_envs[B8G_LO_MAX_MODULES];

static void b8g_lo_lib_close(b8g_lib_t lib) {
  if (lib == NULL) return;
#if defined(_WIN32)
  (void)FreeLibrary(lib);
#else
  (void)dlclose(lib);
#endif
}

static void b8g_lo_copy_name(char *dst, size_t dst_cap, const char *src) {
  size_t len = strlen(src);
  if (len >= dst_cap) len = dst_cap - 1u;
  if (len > 0u) memcpy(dst, src, len);
  dst[len] = '\0';
}

/* --- Recording component_api_t implementation --- */

static component_module_t *host_create_module(component_env_t *env, const char *name) {
  (void)env;
  (void)name;
  return NULL;
}

static void host_set_submodule(component_module_t *target, const char *name,
                               component_module_t *submod) {
  (void)target;
  (void)name;
  (void)submod;
}

static void host_set_method(component_module_t *mod, const char *name,
                            component_callback_fn fn) {
  if (mod == NULL || name == NULL || fn == NULL) return;
  if (mod->method_count >= B8G_LO_MAX_METHODS) return;

  b8g_lo_method_t *slot = &mod->methods[mod->method_count];
  memset(slot, 0, sizeof(*slot));
  b8g_lo_copy_name(slot->name, sizeof(slot->name), name);
  slot->slow_fn = fn;
  slot->return_type = COMPONENT_TYPE_F64;
  mod->method_count += 1;
}

static void host_set_fast_method(component_module_t *mod,
                                 const component_fast_call_def_t *def) {
  if (mod == NULL || def == NULL || def->name == NULL) return;
  if (mod->method_count >= B8G_LO_MAX_METHODS) return;

  b8g_lo_method_t *slot = &mod->methods[mod->method_count];
  memset(slot, 0, sizeof(*slot));
  b8g_lo_copy_name(slot->name, sizeof(slot->name), def->name);
  slot->slow_fn = def->slow_fn;
  slot->fast_fn = def->fast_fn;
  slot->return_type = def->return_type;
  slot->param_count = def->param_count;
  mod->method_count += 1;
}

static void host_set_prop(component_module_t *mod, const char *name,
                          component_getter_fn getter, component_setter_fn setter) {
  (void)mod;
  (void)name;
  (void)getter;
  (void)setter;
}

static void host_set_fast_prop(component_module_t *mod,
                               const component_fast_prop_def_t *def) {
  (void)mod;
  (void)def;
}

static void host_set_constant_i32(component_module_t *mod, const char *name, int32_t val) {
  (void)mod;
  (void)name;
  (void)val;
}

static void host_set_constant_u32(component_module_t *mod, const char *name, uint32_t val) {
  (void)mod;
  (void)name;
  (void)val;
}

static void host_set_constant_i64(component_module_t *mod, const char *name, int64_t val) {
  (void)mod;
  (void)name;
  (void)val;
}

static void host_set_constant_u64(component_module_t *mod, const char *name, uint64_t val) {
  (void)mod;
  (void)name;
  (void)val;
}

static void host_set_constant_f64(component_module_t *mod, const char *name, double val) {
  (void)mod;
  (void)name;
  (void)val;
}

static void host_set_constant_string(component_module_t *mod, const char *name, const char *val) {
  (void)mod;
  (void)name;
  (void)val;
}

static int host_args_length(component_args_t *args) {
  return (args != NULL) ? args->argc : 0;
}

static bool host_arg_bool(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return false;
  return args->argv[index].f64_val != 0.0;
}

static int32_t host_arg_i32(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return 0;
  return (int32_t)args->argv[index].f64_val;
}

static uint32_t host_arg_u32(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return 0u;
  double v = args->argv[index].f64_val;
  return (v >= 0.0) ? (uint32_t)v : (uint32_t)(int32_t)v;
}

static int64_t host_arg_i64(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return 0;
  return (int64_t)args->argv[index].f64_val;
}

static uint64_t host_arg_u64(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return 0u;
  double v = args->argv[index].f64_val;
  return (v >= 0.0) ? (uint64_t)v : (uint64_t)(int64_t)v;
}

static double host_arg_f64(component_args_t *args, int index) {
  if (args == NULL || index < 0 || index >= args->argc) return 0.0;
  return args->argv[index].f64_val;
}

static void *host_arg_pointer(component_args_t *args, int index) {
  (void)args;
  (void)index;
  return NULL;
}

static const char *host_arg_string(component_args_t *args, int index, size_t *out_len) {
  if (args == NULL || index < 0 || index >= args->argc ||
      args->argv[index].kind != B8G_LO_VAL_STR || args->argv[index].str_val == NULL) {
    if (out_len != NULL) *out_len = 0u;
    return "";
  }
  if (out_len != NULL) *out_len = args->argv[index].str_len;
  return args->argv[index].str_val;
}

static uint8_t *host_arg_buffer(component_args_t *args, int index, size_t *out_len) {
  (void)args;
  (void)index;
  if (out_len != NULL) *out_len = 0u;
  return NULL;
}

static void host_return_void(component_args_t *args) {
  if (args != NULL) args->result_f64 = 0.0;
}

static void host_return_bool(component_args_t *args, bool val) {
  if (args != NULL) args->result_f64 = val ? 1.0 : 0.0;
}

static void host_return_i32(component_args_t *args, int32_t val) {
  if (args != NULL) args->result_f64 = (double)val;
}

static void host_return_u32(component_args_t *args, uint32_t val) {
  if (args != NULL) args->result_f64 = (double)val;
}

static void host_return_i64(component_args_t *args, int64_t val) {
  if (args != NULL) args->result_f64 = (double)val;
}

static void host_return_u64(component_args_t *args, uint64_t val) {
  if (args != NULL) args->result_f64 = (double)val;
}

static void host_return_f64(component_args_t *args, double val) {
  if (args != NULL) args->result_f64 = val;
}

static void host_return_pointer(component_args_t *args, void *ptr) {
  (void)args;
  (void)ptr;
}

static void host_return_string(component_args_t *args, const char *str, size_t len) {
  (void)args;
  (void)str;
  (void)len;
}

static void host_return_buffer(component_args_t *args, void *ptr, size_t len) {
  (void)args;
  (void)ptr;
  (void)len;
}

static void *host_create_buffer(component_env_t *env, void *data, size_t length,
                                void (*free_fn)(void *data, void *hint), void *hint) {
  (void)env;
  (void)data;
  (void)length;
  (void)free_fn;
  (void)hint;
  return NULL;
}

static bool host_get_buffer_info(component_args_t *args, int index,
                                 component_buffer_info_t *out_info) {
  (void)args;
  (void)index;
  if (out_info != NULL) {
    out_info->data = NULL;
    out_info->length = 0u;
  }
  return false;
}

static void host_throw_error(component_args_t *args, const char *message) {
  (void)message;
  if (args != NULL) {
    args->has_error = true;
    args->result_f64 = 0.0;
  }
}

static component_async_work_t *host_create_async_work(
    component_env_t *env, const char *name, component_async_execute_fn execute,
    component_async_complete_fn complete, void *data) {
  (void)env;
  (void)name;
  (void)execute;
  (void)complete;
  (void)data;
  return NULL;
}

static void host_queue_async_work(component_async_work_t *work) { (void)work; }
static void host_cancel_async_work(component_async_work_t *work) { (void)work; }
static void host_delete_async_work(component_async_work_t *work) { (void)work; }
static void host_register_external_reference(intptr_t ref) { (void)ref; }

static component_cap_ref_t host_arg_cap(component_args_t *args, int index) {
  component_cap_ref_t empty = {0u, 0u, 0u, 0u};
  (void)args;
  (void)index;
  return empty;
}

static void host_return_cap(component_args_t *args, component_cap_ref_t ref) {
  (void)args;
  (void)ref;
}

static const component_cap_table_t *host_get_cap_table(component_env_t *env) {
  (void)env;
  return NULL;
}

static const component_api_t g_b8g_lo_api = {
    COMPONENT_API_VERSION,
    host_create_module,
    host_set_submodule,
    host_set_method,
    host_set_fast_method,
    host_set_prop,
    host_set_fast_prop,
    host_set_constant_i32,
    host_set_constant_u32,
    host_set_constant_i64,
    host_set_constant_u64,
    host_set_constant_f64,
    host_set_constant_string,
    host_args_length,
    host_arg_bool,
    host_arg_i32,
    host_arg_u32,
    host_arg_i64,
    host_arg_u64,
    host_arg_f64,
    host_arg_pointer,
    host_arg_string,
    host_arg_buffer,
    host_return_void,
    host_return_bool,
    host_return_i32,
    host_return_u32,
    host_return_i64,
    host_return_u64,
    host_return_f64,
    host_return_pointer,
    host_return_string,
    host_return_buffer,
    host_create_buffer,
    host_get_buffer_info,
    host_throw_error,
    host_create_async_work,
    host_queue_async_work,
    host_cancel_async_work,
    host_delete_async_work,
    host_register_external_reference,
    host_arg_cap,
    host_return_cap,
    host_get_cap_table
};

static struct component_module *b8g_lo_get_module(int32_t handle) {
  if (handle < 1 || handle > B8G_LO_MAX_MODULES) return NULL;
  struct component_module *mod = &g_modules[handle - 1];
  return mod->in_use ? mod : NULL;
}

static const b8g_lo_method_t *b8g_lo_find_method(const struct component_module *mod,
                                                 const char *method) {
  if (mod == NULL || method == NULL) return NULL;
  for (int32_t i = 0; i < mod->method_count; ++i) {
    if (strcmp(mod->methods[i].name, method) == 0) {
      return &mod->methods[i];
    }
  }
  return NULL;
}

/* --- Public C11 API --- */

int32_t b8g_lo_load_module(const char *path, const char *mod_name) {
  if (path == NULL || path[0] == '\0' || mod_name == NULL || mod_name[0] == '\0') {
    return -1;
  }

  int32_t slot_idx = -1;
  for (int32_t i = 0; i < B8G_LO_MAX_MODULES; ++i) {
    if (!g_modules[i].in_use) {
      slot_idx = i;
      break;
    }
  }
  if (slot_idx < 0) return -1;

  char sym_name[B8G_LO_SYM_NAME_CAP];
  int written = snprintf(sym_name, sizeof(sym_name), "_register_%s", mod_name);
  if (written <= 0 || (size_t)written >= sizeof(sym_name)) return -1;

  b8g_lib_t lib = b8g_lib_open(path);
  if (lib == NULL) return -1;

  void *sym_raw = b8g_lib_sym_data(lib, sym_name);
  if (sym_raw == NULL) {
    b8g_lo_lib_close(lib);
    return -1;
  }

  b8g_lo_register_fn reg_fn = NULL;
  memcpy(&reg_fn, &sym_raw, sizeof(reg_fn));
  const component_module_descriptor_t *desc =
      (const component_module_descriptor_t *)reg_fn();
  if (!b8g_module_descriptor_is_valid(desc, COMPONENT_API_VERSION)) {
    b8g_lo_lib_close(lib);
    return -1;
  }

  struct component_module *mod = &g_modules[slot_idx];
  memset(mod, 0, sizeof(*mod));
  mod->in_use = true;
  mod->lib = lib;
  g_envs[slot_idx].slot = slot_idx;

  if (desc->init_fn(&g_envs[slot_idx], mod, &g_b8g_lo_api) != 0) {
    b8g_lo_lib_close(lib);
    memset(mod, 0, sizeof(*mod));
    return -1;
  }

  return slot_idx + 1;
}

int32_t b8g_lo_method_count(int32_t handle) {
  const struct component_module *mod = b8g_lo_get_module(handle);
  return (mod != NULL) ? mod->method_count : -1;
}

double b8g_lo_call_f64(int32_t handle, const char *method, double a0, double a1, double a2) {
  const struct component_module *mod = b8g_lo_get_module(handle);
  const b8g_lo_method_t *fn = b8g_lo_find_method(mod, method);
  if (fn == NULL || fn->slow_fn == NULL) return 0.0;

  struct component_args args;
  memset(&args, 0, sizeof(args));
  args.argc = 3;
  args.argv[0].kind = B8G_LO_VAL_F64;
  args.argv[0].f64_val = a0;
  args.argv[1].kind = B8G_LO_VAL_F64;
  args.argv[1].f64_val = a1;
  args.argv[2].kind = B8G_LO_VAL_F64;
  args.argv[2].f64_val = a2;

  fn->slow_fn(&args);
  return args.has_error ? 0.0 : args.result_f64;
}

double b8g_lo_call_str_f64(int32_t handle, const char *method, const char *s0, const char *s1,
                           double a0, double a1, double a2) {
  const struct component_module *mod = b8g_lo_get_module(handle);
  const b8g_lo_method_t *fn = b8g_lo_find_method(mod, method);
  if (fn == NULL || fn->slow_fn == NULL) return 0.0;

  const char *str0 = (s0 != NULL) ? s0 : "";
  const char *str1 = (s1 != NULL) ? s1 : "";

  struct component_args args;
  memset(&args, 0, sizeof(args));
  args.argc = 5;
  args.argv[0].kind = B8G_LO_VAL_STR;
  args.argv[0].str_val = str0;
  args.argv[0].str_len = strlen(str0);
  args.argv[1].kind = B8G_LO_VAL_STR;
  args.argv[1].str_val = str1;
  args.argv[1].str_len = strlen(str1);
  args.argv[2].kind = B8G_LO_VAL_F64;
  args.argv[2].f64_val = a0;
  args.argv[3].kind = B8G_LO_VAL_F64;
  args.argv[3].f64_val = a1;
  args.argv[4].kind = B8G_LO_VAL_F64;
  args.argv[4].f64_val = a2;

  fn->slow_fn(&args);
  return args.has_error ? 0.0 : args.result_f64;
}

void b8g_lo_unload_module(int32_t handle) {
  struct component_module *mod = b8g_lo_get_module(handle);
  if (mod == NULL) return;
  b8g_lo_lib_close(mod->lib);
  memset(mod, 0, sizeof(*mod));
}
