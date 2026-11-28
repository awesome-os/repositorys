/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-abi-node.c - Outer narrative entry for the native `b8g-abi.node` addon.
 *
 * Reads top-to-bottom like a short chapter:
 *   1. Open shared libraries on the host OS        (`src/platform-dl.h`)
 *   2. Bind Node-API from the running node process (`src/napi-symbols.h`)
 *   3. Bridge Component ABI v2 onto JS values      (`src/component-bridge.h`)
 *   4. Expose `loadComponent(path, name)` & `abiVersion` to JavaScript.
 */
#if defined(_WIN32) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>

#include "src/platform-dl.h"
#include "src/napi-symbols.h"
#include "src/component-bridge.h"

typedef void *(*b8g_register_fn)(void);

static const component_module_descriptor_t *resolve_descriptor(
    napi_env env, const char *dll_path, const char *mod_name) {
  b8g_lib_t lib = b8g_lib_open(dll_path);
  if (lib == NULL) {
    char msg[1200];
    snprintf(msg, sizeof(msg), "failed to load component library: %s", dll_path);
    g_napi.throw_error(env, "B8G_DLOPEN", msg);
    return NULL;
  }

  char sym_name[300];
  snprintf(sym_name, sizeof(sym_name), "_register_%s", mod_name);
  void *sym_raw = b8g_lib_sym_data(lib, sym_name);
  if (sym_raw == NULL) {
    char msg[400];
    snprintf(msg, sizeof(msg), "component descriptor symbol not found: %s", sym_name);
    g_napi.throw_error(env, "B8G_SYMBOL", msg);
    return NULL;
  }

  b8g_register_fn reg_fn = NULL;
  memcpy(&reg_fn, &sym_raw, sizeof(reg_fn));
  const component_module_descriptor_t *desc =
      (const component_module_descriptor_t *)reg_fn();
  if (!b8g_module_descriptor_is_valid(desc, COMPONENT_API_VERSION)) {
    g_napi.throw_error(env, "B8G_ABI", "invalid or incompatible COMPONENT_MODULE descriptor");
    return NULL;
  }
  return desc;
}

static napi_value js_load_component(napi_env env, napi_callback_info info) {
  size_t argc = 2;
  napi_value argv[2];
  if (g_napi.get_cb_info(env, info, &argc, argv, NULL, NULL) != napi_ok ||
      argc < 2) {
    g_napi.throw_error(env, "B8G_ARGS", "loadComponent(dllPath, moduleName) requires 2 strings");
    return NULL;
  }

  char dll_path[1024];
  char mod_name[256];
  size_t ignored = 0;
  g_napi.get_value_string_utf8(env, argv[0], dll_path, sizeof(dll_path), &ignored);
  g_napi.get_value_string_utf8(env, argv[1], mod_name, sizeof(mod_name), &ignored);

  const component_module_descriptor_t *desc = resolve_descriptor(env, dll_path, mod_name);
  if (desc == NULL) return NULL;

  struct component_env cenv = { env };
  struct component_module *cmod = host_create_module(&cenv, mod_name);
  if (cmod == NULL) {
    g_napi.throw_error(env, "B8G_OOM", "module pool exhausted");
    return NULL;
  }

  if (desc->init_fn(&cenv, cmod, &g_napi_component_api) != 0) {
    g_napi.throw_error(env, "B8G_INIT", "component init_fn returned non-zero");
    return NULL;
  }
  return cmod->obj;
}

COMPONENT_EXPORT napi_value napi_register_module_v1(napi_env env,
                                                    napi_value exports) {
  napi_value fn = NULL;
  napi_value ver = NULL;
  if (!b8g_napi_load_symbols()) return NULL;

  if (g_napi.create_function(env, "loadComponent", NAPI_AUTO_LENGTH,
                             js_load_component, NULL, &fn) == napi_ok) {
    g_napi.set_named_property(env, exports, "loadComponent", fn);
  }
  if (g_napi.create_uint32(env, COMPONENT_API_VERSION, &ver) == napi_ok) {
    g_napi.set_named_property(env, exports, "abiVersion", ver);
  }
  return exports;
}
