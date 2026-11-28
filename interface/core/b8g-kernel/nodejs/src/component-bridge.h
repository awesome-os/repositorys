/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * component-bridge.h - Maps B8G Component ABI v2 (`component_api_t`) onto
 * Node-API objects, functions, constants, arguments, and return values.
 */
#ifndef B8G_NODEJS_SRC_COMPONENT_BRIDGE_H
#define B8G_NODEJS_SRC_COMPONENT_BRIDGE_H

#include "b8g-abi.h"
#include "napi-symbols.h"

#define B8G_MAX_CALLBACKS 512u
#define B8G_MAX_MODULES 64u
#define B8G_MAX_ARGS 16u

typedef struct {
  component_callback_fn fn;
} b8g_cb_slot_t;

static b8g_cb_slot_t g_cb_slots[B8G_MAX_CALLBACKS];
static uint32_t g_cb_count = 0;

struct component_env {
  napi_env env;
};

struct component_module {
  napi_env env;
  napi_value obj;
};

static struct component_module g_mod_pool[B8G_MAX_MODULES];
static uint32_t g_mod_count = 0;

struct component_args {
  napi_env env;
  size_t argc;
  napi_value argv[B8G_MAX_ARGS];
  napi_value result;
  bool has_result;
  bool threw;
  char str_scratch[4096];
};

static napi_value b8g_method_trampoline(napi_env env, napi_callback_info info) {
  struct component_args args;
  void *data = NULL;
  b8g_cb_slot_t *slot;

  memset(&args, 0, sizeof(args));
  args.env = env;
  args.argc = B8G_MAX_ARGS;
  if (g_napi.get_cb_info(env, info, &args.argc, args.argv, NULL, &data) !=
      napi_ok) {
    return NULL;
  }
  slot = (b8g_cb_slot_t *)data;
  if (slot == NULL || slot->fn == NULL) {
    g_napi.throw_error(env, "B8G_ERR", "null component callback");
    return NULL;
  }

  slot->fn(&args);

  if (args.threw) return NULL;
  if (args.has_result) return args.result;

  napi_value undef = NULL;
  g_napi.get_undefined(env, &undef);
  return undef;
}

static component_module_t *host_create_module(component_env_t *env,
                                              const char *name) {
  (void)name;
  if (env == NULL || g_mod_count >= B8G_MAX_MODULES) return NULL;
  struct component_module *m = &g_mod_pool[g_mod_count++];
  m->env = env->env;
  m->obj = NULL;
  if (g_napi.create_object(env->env, &m->obj) != napi_ok) return NULL;
  return m;
}

static void host_set_submodule(component_module_t *target, const char *name,
                               component_module_t *submod) {
  if (target == NULL || submod == NULL || name == NULL) return;
  g_napi.set_named_property(target->env, target->obj, name, submod->obj);
}

static void host_set_method(component_module_t *mod, const char *name,
                            component_callback_fn fn) {
  napi_value js_fn = NULL;
  b8g_cb_slot_t *slot;
  if (mod == NULL || name == NULL || fn == NULL) return;
  if (g_cb_count >= B8G_MAX_CALLBACKS) return;
  slot = &g_cb_slots[g_cb_count++];
  slot->fn = fn;
  if (g_napi.create_function(mod->env, name, NAPI_AUTO_LENGTH,
                             b8g_method_trampoline, slot, &js_fn) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, js_fn);
  }
}

static void host_set_fast_method(component_module_t *mod,
                                 const component_fast_call_def_t *def) {
  if (def != NULL) host_set_method(mod, def->name, def->slow_fn);
}

static void host_set_constant_i32(component_module_t *mod, const char *name,
                                  int32_t val) {
  napi_value v = NULL;
  if (mod && name && g_napi.create_int32(mod->env, val, &v) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static void host_set_constant_u32(component_module_t *mod, const char *name,
                                  uint32_t val) {
  napi_value v = NULL;
  if (mod && name && g_napi.create_uint32(mod->env, val, &v) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static void host_set_constant_i64(component_module_t *mod, const char *name,
                                  int64_t val) {
  napi_value v = NULL;
  if (mod && name && g_napi.create_int64(mod->env, val, &v) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static void host_set_constant_u64(component_module_t *mod, const char *name,
                                  uint64_t val) {
  napi_value v = NULL;
  if (!mod || !name) return;
  if (val <= 9007199254740991ULL) {
    if (g_napi.create_double(mod->env, (double)val, &v) == napi_ok) {
      g_napi.set_named_property(mod->env, mod->obj, name, v);
    }
  } else if (g_napi.create_bigint_uint64(mod->env, val, &v) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static void host_set_constant_f64(component_module_t *mod, const char *name,
                                  double val) {
  napi_value v = NULL;
  if (mod && name && g_napi.create_double(mod->env, val, &v) == napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static void host_set_constant_string(component_module_t *mod, const char *name,
                                     const char *val) {
  napi_value v = NULL;
  if (mod && name && val &&
      g_napi.create_string_utf8(mod->env, val, NAPI_AUTO_LENGTH, &v) ==
          napi_ok) {
    g_napi.set_named_property(mod->env, mod->obj, name, v);
  }
}

static int host_args_length(component_args_t *args) {
  return args ? (int)args->argc : 0;
}

static bool host_arg_bool(component_args_t *args, int idx) {
  bool out = false;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return false;
  g_napi.get_value_bool(args->env, args->argv[idx], &out);
  return out;
}

static int32_t host_arg_i32(component_args_t *args, int idx) {
  int32_t out = 0;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return 0;
  g_napi.get_value_int32(args->env, args->argv[idx], &out);
  return out;
}

static uint32_t host_arg_u32(component_args_t *args, int idx) {
  uint32_t out = 0;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return 0;
  g_napi.get_value_uint32(args->env, args->argv[idx], &out);
  return out;
}

static int64_t host_arg_i64(component_args_t *args, int idx) {
  napi_valuetype t = napi_undefined;
  int64_t out = 0;
  bool lossless = false;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return 0;
  if (g_napi.typeof_val(args->env, args->argv[idx], &t) == napi_ok &&
      t == napi_bigint) {
    g_napi.get_value_bigint_int64(args->env, args->argv[idx], &out, &lossless);
    return out;
  }
  g_napi.get_value_int64(args->env, args->argv[idx], &out);
  return out;
}

static uint64_t host_arg_u64(component_args_t *args, int idx) {
  napi_valuetype t = napi_undefined;
  uint64_t out = 0;
  bool lossless = false;
  double d = 0.0;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return 0;
  if (g_napi.typeof_val(args->env, args->argv[idx], &t) == napi_ok &&
      t == napi_bigint) {
    g_napi.get_value_bigint_uint64(args->env, args->argv[idx], &out, &lossless);
    return out;
  }
  if (g_napi.get_value_double(args->env, args->argv[idx], &d) == napi_ok &&
      d >= 0.0) {
    return (uint64_t)d;
  }
  return 0;
}

static double host_arg_f64(component_args_t *args, int idx) {
  double out = 0.0;
  if (!args || idx < 0 || (size_t)idx >= args->argc) return 0.0;
  g_napi.get_value_double(args->env, args->argv[idx], &out);
  return out;
}

static const char *host_arg_string(component_args_t *args, int idx,
                                   size_t *out_len) {
  size_t len = 0;
  if (!args || idx < 0 || (size_t)idx >= args->argc) {
    if (out_len) *out_len = 0;
    return "";
  }
  g_napi.get_value_string_utf8(args->env, args->argv[idx], args->str_scratch,
                               sizeof(args->str_scratch), &len);
  if (out_len) *out_len = len;
  return args->str_scratch;
}

static uint8_t *host_arg_buffer(component_args_t *args, int idx,
                                size_t *out_len) {
  void *data = NULL;
  size_t len = 0;
  if (!args || idx < 0 || (size_t)idx >= args->argc ||
      g_napi.get_buffer_info(args->env, args->argv[idx], &data, &len) !=
          napi_ok) {
    if (out_len) *out_len = 0;
    return NULL;
  }
  if (out_len) *out_len = len;
  return (uint8_t *)data;
}

static bool host_get_buffer_info(component_args_t *args, int idx,
                                 component_buffer_info_t *out_info) {
  if (!args || !out_info || idx < 0 || (size_t)idx >= args->argc) return false;
  return g_napi.get_buffer_info(args->env, args->argv[idx], &out_info->data,
                                &out_info->length) == napi_ok;
}

static void host_return_void(component_args_t *args) {
  if (args) args->has_result = false;
}

static void host_return_bool(component_args_t *args, bool val) {
  if (args && g_napi.get_boolean(args->env, val, &args->result) == napi_ok) {
    args->has_result = true;
  }
}

static void host_return_i32(component_args_t *args, int32_t val) {
  if (args && g_napi.create_int32(args->env, val, &args->result) == napi_ok) {
    args->has_result = true;
  }
}

static void host_return_u32(component_args_t *args, uint32_t val) {
  if (args && g_napi.create_uint32(args->env, val, &args->result) == napi_ok) {
    args->has_result = true;
  }
}

static void host_return_i64(component_args_t *args, int64_t val) {
  if (args && g_napi.create_int64(args->env, val, &args->result) == napi_ok) {
    args->has_result = true;
  }
}

static void host_return_u64(component_args_t *args, uint64_t val) {
  if (!args) return;
  if (val <= 9007199254740991ULL) {
    if (g_napi.create_double(args->env, (double)val, &args->result) == napi_ok) {
      args->has_result = true;
    }
  } else if (g_napi.create_bigint_uint64(args->env, val, &args->result) ==
             napi_ok) {
    args->has_result = true;
  }
}

static void host_return_f64(component_args_t *args, double val) {
  if (args && g_napi.create_double(args->env, val, &args->result) == napi_ok) {
    args->has_result = true;
  }
}

static void host_return_string(component_args_t *args, const char *str,
                               size_t len) {
  if (args && str &&
      g_napi.create_string_utf8(args->env, str, len, &args->result) ==
          napi_ok) {
    args->has_result = true;
  }
}

static void host_return_buffer(component_args_t *args, void *ptr, size_t len) {
  if (args &&
      g_napi.create_buffer_copy(args->env, len, ptr, NULL, &args->result) ==
          napi_ok) {
    args->has_result = true;
  }
}

static void host_throw_error(component_args_t *args, const char *message) {
  if (!args) return;
  g_napi.throw_error(args->env, "B8G_COMPONENT_ERROR",
                     message ? message : "component error");
  args->threw = true;
}

static const component_api_t g_napi_component_api = {
    COMPONENT_API_VERSION,
    host_create_module,
    host_set_submodule,
    host_set_method,
    host_set_fast_method,
    NULL,
    NULL,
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
    NULL,
    host_arg_string,
    host_arg_buffer,
    host_return_void,
    host_return_bool,
    host_return_i32,
    host_return_u32,
    host_return_i64,
    host_return_u64,
    host_return_f64,
    NULL,
    host_return_string,
    host_return_buffer,
    NULL,
    host_get_buffer_info,
    host_throw_error,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    NULL};

#endif /* B8G_NODEJS_SRC_COMPONENT_BRIDGE_H */
