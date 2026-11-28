/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-kernel.h - Freestanding C11 B8G capability-dispatch microkernel.
 *
 * RAM-only, capability based, zero heap allocation, zero OS dependencies.
 * Every shared ABI type comes from `b8g-abi.h`.
 *
 * The kernel enforces nothing on its own: authority, quaternion locking, and
 * the back-propagated revocation chain live outside and are injected as a
 * versioned `b8g_guard_vtable_t`. Without a guard the kernel fails closed.
 */
#ifndef B8G_KERNEL_H
#define B8G_KERNEL_H

#include "b8g-abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef B8G_KERNEL_MAX_TASKS
#define B8G_KERNEL_MAX_TASKS 8u
#endif

#ifndef B8G_KERNEL_MAX_CAPS
#define B8G_KERNEL_MAX_CAPS 16u
#endif

#ifndef B8G_KERNEL_RING_ENTRIES
#define B8G_KERNEL_RING_ENTRIES 16u
#endif

B8G_STATIC_ASSERT(B8G_KERNEL_MAX_TASKS > 0u, "B8G_KERNEL_MAX_TASKS must be > 0");
B8G_STATIC_ASSERT(B8G_KERNEL_MAX_CAPS >= 2u, "B8G_KERNEL_MAX_CAPS must be >= 2 (slot 0 is null)");
B8G_STATIC_ASSERT((B8G_KERNEL_RING_ENTRIES & (B8G_KERNEL_RING_ENTRIES - 1u)) == 0u &&
                      B8G_KERNEL_RING_ENTRIES > 0u,
                  "B8G_KERNEL_RING_ENTRIES must be a power of two");

typedef enum b8g_err {
  B8G_OK = 0,
  B8G_ERR_INCOMPATIBLE_GUARD = 1,
  B8G_ERR_INVALID_DESCRIPTOR = 2,
  B8G_ERR_INVALID_RING = 3,
  B8G_ERR_INVALID_SPEC = 4,
  B8G_ERR_DUPLICATE_SLOT = 5,
  B8G_ERR_NO_FREE_TASK = 6,
  B8G_ERR_NO_FREE_SLOT = 7,
  B8G_ERR_NO_SUCH_TASK = 8,
  B8G_ERR_RING_FULL = 9,
  B8G_ERR_NO_ROLLBACK = 10
} b8g_err_t;

typedef struct b8g_cap_slot {
  b8g_cap_handler_fn handler;
  void *ctx;
  uint64_t lock;
  uint64_t mask;
  bool live;
} b8g_cap_slot_t;

typedef struct b8g_task {
  b8g_task_arena_t arena;
  const component_module_descriptor_t *descriptor;
  b8g_cap_slot_t caps[B8G_KERNEL_MAX_CAPS];
  b8g_ring_entry_t sq[B8G_KERNEL_RING_ENTRIES];
  b8g_ring_entry_t cq[B8G_KERNEL_RING_ENTRIES];
} b8g_task_t;

typedef struct b8g_kernel {
  b8g_task_t tasks[B8G_KERNEL_MAX_TASKS];
  const b8g_guard_vtable_t *guard;
  uint32_t cursor;
} b8g_kernel_t;

/* Guard compatibility check (magic, version >= 3, struct_size, gate != NULL). */
bool b8g_guard_is_compatible(const b8g_guard_vtable_t *g);

/* Resets the kernel in place and installs the external guard (NULL = fail closed). */
b8g_err_t b8g_kernel_init(b8g_kernel_t *k, const b8g_guard_vtable_t *guard);

/* Imperative task creation and capability grant. */
b8g_err_t b8g_kernel_spawn(b8g_kernel_t *k,
                           const component_module_descriptor_t *descriptor,
                           uint32_t *out_task_id);

b8g_err_t b8g_kernel_grant(b8g_kernel_t *k, uint32_t task_id,
                           b8g_cap_handler_fn handler, void *ctx,
                           uint64_t lock, uint64_t mask, uint32_t *out_slot);

/* Declarative, atomic all-or-nothing task creation from a versioned manifest. */
b8g_err_t b8g_kernel_materialize(b8g_kernel_t *k, const b8g_task_spec_t *spec,
                                 uint32_t *out_slots, uint32_t out_slots_len,
                                 uint32_t *out_task_id);

/* Built-in task ring operations. */
b8g_err_t b8g_kernel_submit(b8g_kernel_t *k, uint32_t task_id,
                            const b8g_ring_entry_t *entry);

bool b8g_kernel_pop_completion(b8g_kernel_t *k, uint32_t task_id,
                               b8g_ring_entry_t *out_entry);

/* Round-robin dispatch across all live tasks. */
bool b8g_kernel_step(b8g_kernel_t *k);
size_t b8g_kernel_run(b8g_kernel_t *k, size_t budget);

/* Mode B (Default): batched drain on built-in ring or guest-owned shared ring. */
b8g_err_t b8g_kernel_kick(b8g_kernel_t *k, uint32_t task_id, uint32_t max_ops,
                          uint32_t *out_done);

b8g_err_t b8g_kernel_kick_ring(b8g_kernel_t *k, uint32_t task_id,
                               b8g_task_arena_t *ext_arena,
                               const b8g_ring_entry_t *sq,
                               b8g_ring_entry_t *cq, uint32_t ring_cap,
                               uint32_t max_ops, uint32_t *out_done);

/* Eager cross-task revocation from the outside chain. Returns dropped slot count. */
size_t b8g_kernel_notify_revoked(b8g_kernel_t *k, uint64_t lock);

/* Consumer-counted zero-zombie lifecycle. */
b8g_err_t b8g_kernel_retain(b8g_kernel_t *k, uint32_t task_id);
b8g_err_t b8g_kernel_release(b8g_kernel_t *k, uint32_t task_id);

/* Delegates rollback to the external guard; returns B8G_ERR_NO_ROLLBACK if unset. */
b8g_err_t b8g_kernel_rollback(b8g_kernel_t *k, uint32_t task_id, int32_t *out_rc);

/* Read-only view of a live task's 64-byte arena header (NULL if not live). */
const b8g_task_arena_t *b8g_kernel_arena(const b8g_kernel_t *k, uint32_t task_id);

#ifdef __cplusplus
}
#endif

#endif /* B8G_KERNEL_H */
