/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * host-bridge.c - Pure C11 end-to-end vertical slice connecting:
 *   1. `demo-component.c` (links against nothing, exports COMPONENT_MODULE(demo, ...))
 *   2. Minimal `component_api_t` host adapter turning fast_fn into a kernel cap slot
 *   3. External constant-time bitmask guard (`((token & mask) ^ mask) == 0`)
 *   4. Freestanding C11 `kernel/b8g-kernel.c`
 *
 * Build & run with LLVM/Clang:
 *   clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I../../../../kernel \
 *     ../../../../kernel/b8g-kernel.c demo-component.c host-bridge.c -o host-bridge.exe
 *   ./host-bridge.exe
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "b8g-kernel.h"

extern void *_register_demo(void);

typedef uint64_t (*fast_add_fn)(uint64_t, uint64_t);

typedef struct bitmask_guard {
  uint64_t token;
  uint64_t revoked_lock;
  uint32_t unloaded_count;
} bitmask_guard_t;

static uint32_t bitmask_gate(void *ctx, uint64_t lock, uint64_t required_mask) {
  bitmask_guard_t *g = (bitmask_guard_t *)ctx;
  if (lock == g->revoked_lock && lock != 0u) return B8G_GATE_REVOKED;
  bool ok = ((g->token & required_mask) ^ required_mask) == 0u;
  return ok ? B8G_GATE_ALLOW : B8G_GATE_DENY;
}

static void bitmask_unloaded(void *ctx, uint32_t task_id, uint32_t generation) {
  (void)task_id;
  (void)generation;
  ((bitmask_guard_t *)ctx)->unloaded_count += 1u;
}

typedef struct host_bridge {
  b8g_kernel_t *k;
  uint32_t task_id;
  uint64_t lock;
  uint64_t mask;
  uint32_t granted_slot;
  int32_t constant_version;
} host_bridge_t;

static uint32_t fast_add_adapter(void *ctx, b8g_ring_entry_t *entry, void *arena) {
  (void)arena;
  fast_add_fn fn = (fast_add_fn)ctx;
  entry->tag[0] = fn(entry->tag[0], entry->tag[1]);
  return B8G_STATUS_OK;
}

static void bridge_set_constant_i32(component_module_t *mod, const char *name, int32_t val) {
  host_bridge_t *b = (host_bridge_t *)mod;
  if (strcmp(name, "version") == 0) b->constant_version = val;
}

static void bridge_set_fast_method(component_module_t *mod,
                                   const component_fast_call_def_t *def) {
  host_bridge_t *b = (host_bridge_t *)mod;
  if (def == NULL || def->fast_fn == NULL) return;
  b8g_kernel_grant(b->k, b->task_id, fast_add_adapter, def->fast_fn,
                   b->lock, b->mask, &b->granted_slot);
}

int main(void) {
  const uint64_t CAP_MATH = 1ULL << 0;
  const uint64_t LOCK_DEMO = 0xDE000001ULL;

  const component_module_descriptor_t *desc =
      (const component_module_descriptor_t *)_register_demo();
  assert(b8g_module_descriptor_is_valid(desc, COMPONENT_API_VERSION));

  bitmask_guard_t guard_state = { .token = CAP_MATH, .revoked_lock = 0u, .unloaded_count = 0u };
  b8g_guard_vtable_t guard_vt;
  memset(&guard_vt, 0, sizeof(guard_vt));
  b8g_vtable_header_init(&guard_vt.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(guard_vt), 0u, 0u, 0u);
  guard_vt.ctx = &guard_state;
  guard_vt.gate = bitmask_gate;
  guard_vt.on_unloaded = bitmask_unloaded;

  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &guard_vt) == B8G_OK);

  uint32_t task = 0u;
  assert(b8g_kernel_spawn(&k, desc, &task) == B8G_OK);

  host_bridge_t bridge = {
      .k = &k, .task_id = task, .lock = LOCK_DEMO, .mask = CAP_MATH,
      .granted_slot = 0u, .constant_version = 0
  };
  component_api_t api;
  memset(&api, 0, sizeof(api));
  api.version = COMPONENT_API_VERSION;
  api.set_constant_i32 = bridge_set_constant_i32;
  api.set_fast_method = bridge_set_fast_method;

  assert(desc->init_fn(NULL, (component_module_t *)&bridge, &api) == 0);
  assert(bridge.constant_version == 1);
  assert(bridge.granted_slot >= 1u);

  /* Dispatch through ring -> guard allows -> C fast_fn runs (40 + 2 = 42). */
  b8g_ring_entry_t req, res;
  memset(&req, 0, sizeof(req));
  req.cap_handle = bridge.granted_slot;
  req.tag[0] = 40u;
  req.tag[1] = 2u;
  assert(b8g_kernel_submit(&k, task, &req) == B8G_OK);
  assert(b8g_kernel_run(&k, 8u) == 1u);
  assert(b8g_kernel_pop_completion(&k, task, &res));
  assert(res.status == B8G_STATUS_OK && res.tag[0] == 42u);

  /* Narrow token -> guard denies while keeping slot. */
  guard_state.token = 0u;
  assert(b8g_kernel_submit(&k, task, &req) == B8G_OK);
  b8g_kernel_run(&k, 8u);
  assert(b8g_kernel_pop_completion(&k, task, &res) && res.status == B8G_STATUS_DENIED);

  /* Revoke lock -> guard returns REVOKED, kernel permanently drops slot. */
  guard_state.revoked_lock = LOCK_DEMO;
  assert(b8g_kernel_submit(&k, task, &req) == B8G_OK);
  assert(b8g_kernel_submit(&k, task, &req) == B8G_OK);
  b8g_kernel_run(&k, 8u);
  assert(b8g_kernel_pop_completion(&k, task, &res) && res.status == B8G_STATUS_REVOKED);
  assert(b8g_kernel_pop_completion(&k, task, &res) && res.status == B8G_STATUS_NO_CAP);

  /* Release last consumer -> task unloads, RAM zeroed, guard notified. */
  assert(b8g_kernel_release(&k, task) == B8G_OK);
  assert(guard_state.unloaded_count == 1u);
  assert(b8g_kernel_arena(&k, task) == NULL);

  puts("host-bridge: C11 vertical slice passed.");
  return 0;
}
