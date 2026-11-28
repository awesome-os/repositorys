/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * demo-component.c - Minimal C11 component for the B8G vertical slice.
 *
 * Links against NOTHING. Includes only `b8g-abi.h`, exports `_register_demo`
 * via COMPONENT_MODULE(), and registers a dual-path method (fast_fn + slow_fn)
 * through the host-injected `component_api_t` table.
 */
#include "b8g-abi.h"

/* Direct fast path: pure register arithmetic, no wrapper frames. */
static uint64_t demo_add_fast(uint64_t a, uint64_t b) {
  return a + b;
}

/* Generic slow path: uses the injected component_api_t table. */
static const component_api_t *g_api = NULL;

static void demo_add_slow(component_args_t *args) {
  if (g_api == NULL) return;
  uint64_t a = g_api->arg_u64(args, 0);
  uint64_t b = g_api->arg_u64(args, 1);
  g_api->return_u64(args, a + b);
}

static const component_type_t kAddParams[2] = {
    COMPONENT_TYPE_U64,
    COMPONENT_TYPE_U64,
};

static const component_fast_call_def_t kAddDef = {
    "add",
    (void *)demo_add_fast,
    demo_add_slow,
    COMPONENT_TYPE_U64,
    2,
    kAddParams,
    false,
};

static int demo_init(component_env_t *env, component_module_t *exports,
                     const component_api_t *api) {
  (void)env;
  if (!b8g_api_is_compatible(api, 1)) return -1;
  g_api = api;
  api->set_constant_i32(exports, "version", 1);
  api->set_fast_method(exports, &kAddDef);
  return 0;
}

COMPONENT_MODULE(demo, demo_init)
