/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * policy-guard.h - Wires an effective b8g_policy_t into kernel b8g_guard_vtable_t.
 *
 * Keeps `kernel/b8g-kernel.c` policy-free: the kernel calls `gate()` on every
 * ring dispatch and `on_unloaded()` when the last consumer releases a task.
 */
#ifndef B8G_SYSROOT_SRC_POLICY_GUARD_H
#define B8G_SYSROOT_SRC_POLICY_GUARD_H

#include "policy-axes.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct b8g_policy_guard {
  b8g_policy_t effective;
  uint64_t revoked_lock;
  uint32_t unloaded_count;
} b8g_policy_guard_t;

static inline uint32_t b8g_policy_gate_fn(void *ctx, uint64_t lock,
                                          uint64_t required_mask) {
  b8g_policy_guard_t *g = (b8g_policy_guard_t *)ctx;
  if (g == NULL) return B8G_GATE_DENY;
  if (lock != 0u && lock == g->revoked_lock) return B8G_GATE_REVOKED;
  /* Branchless constant-time capability check */
  bool ok = ((g->effective.cap_mask & required_mask) ^ required_mask) == 0u;
  return ok ? B8G_GATE_ALLOW : B8G_GATE_DENY;
}

static inline void b8g_policy_unloaded_fn(void *ctx, uint32_t task_id,
                                          uint32_t generation) {
  (void)task_id;
  (void)generation;
  if (ctx != NULL) ((b8g_policy_guard_t *)ctx)->unloaded_count += 1u;
}

static inline b8g_guard_vtable_t b8g_policy_make_guard(b8g_policy_guard_t *state) {
  b8g_guard_vtable_t vt;
  b8g_vtable_header_init(&vt.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(b8g_guard_vtable_t), 0u, 0u, 0u);
  vt.ctx = state;
  vt.gate = b8g_policy_gate_fn;
  vt.on_unloaded = b8g_policy_unloaded_fn;
  vt.rollback = NULL;
  return vt;
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_SRC_POLICY_GUARD_H */
