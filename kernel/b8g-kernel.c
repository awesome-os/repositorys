/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-kernel.c - Freestanding C11 implementation of the B8G microkernel.
 *
 * Zero stdlib, zero heap allocation, compiles cleanly with `-ffreestanding`
 * across x86_64, aarch64, riscv64, and wasm32-wasip1.
 */
#include "b8g-kernel.h"

enum { RING_MASK = B8G_KERNEL_RING_ENTRIES - 1 };

static void zero_bytes(void *dst, size_t n) {
  volatile uint8_t *p = (volatile uint8_t *)dst;
  for (size_t i = 0; i < n; ++i) p[i] = 0;
}

static bool task_is_live(const b8g_task_t *t) {
  return t->arena.state == B8G_TASK_STATE_LIVE;
}

static uint32_t task_sq_len(const b8g_task_t *t) {
  return (uint32_t)(t->arena.sq_tail - t->arena.sq_head);
}

static uint32_t task_cq_len(const b8g_task_t *t) {
  return (uint32_t)(t->arena.cq_tail - t->arena.cq_head);
}

static void reset_task(b8g_task_t *t, uint32_t task_id, uint32_t generation) {
  zero_bytes(t, sizeof(*t));
  t->arena.magic = B8G_ARENA_MAGIC_V3;
  t->arena.abi_version = B8G_ARENA_VERSION;
  t->arena.task_id = task_id;
  t->arena.generation = generation;
}

static b8g_task_t *live_task(b8g_kernel_t *k, uint32_t task_id) {
  if (k == NULL || task_id >= B8G_KERNEL_MAX_TASKS) return NULL;
  b8g_task_t *t = &k->tasks[task_id];
  return task_is_live(t) ? t : NULL;
}

static uint32_t dispatch_entry(b8g_kernel_t *k, b8g_task_t *t, b8g_ring_entry_t *e) {
  uint32_t slot_idx = e->cap_handle;
  if (slot_idx == 0u || slot_idx >= B8G_KERNEL_MAX_CAPS || !t->caps[slot_idx].live) {
    t->arena.refused += 1u;
    return B8G_STATUS_NO_CAP;
  }
  b8g_cap_slot_t *s = &t->caps[slot_idx];
  if (k->guard == NULL || k->guard->gate == NULL) {
    t->arena.refused += 1u;
    return B8G_STATUS_DENIED;
  }
  uint32_t verdict = k->guard->gate(k->guard->ctx, s->lock, s->mask);
  if (verdict == B8G_GATE_REVOKED) {
    zero_bytes(s, sizeof(*s));
    t->arena.refused += 1u;
    return B8G_STATUS_REVOKED;
  }
  if (verdict != B8G_GATE_ALLOW) {
    t->arena.refused += 1u;
    return B8G_STATUS_DENIED;
  }
  t->arena.dispatched += 1u;
  return s->handler(s->ctx, e, &t->arena);
}

bool b8g_guard_is_compatible(const b8g_guard_vtable_t *g) {
  if (g == NULL) return false;
  if (!b8g_vtable_is_compatible(&g->header, B8G_GUARD_ABI_VERSION,
                                (uint32_t)sizeof(b8g_guard_vtable_t), 0u)) {
    return false;
  }
  return g->gate != NULL;
}

b8g_err_t b8g_kernel_init(b8g_kernel_t *k, const b8g_guard_vtable_t *guard) {
  if (k == NULL) return B8G_ERR_INVALID_SPEC;
  if (guard != NULL && !b8g_guard_is_compatible(guard)) {
    return B8G_ERR_INCOMPATIBLE_GUARD;
  }
  k->guard = guard;
  k->cursor = 0u;
  for (uint32_t i = 0u; i < B8G_KERNEL_MAX_TASKS; ++i) {
    reset_task(&k->tasks[i], i, 0u);
  }
  return B8G_OK;
}

b8g_err_t b8g_kernel_spawn(b8g_kernel_t *k,
                           const component_module_descriptor_t *descriptor,
                           uint32_t *out_task_id) {
  if (k == NULL) return B8G_ERR_INVALID_SPEC;
  if (descriptor != NULL &&
      !b8g_module_descriptor_is_valid(descriptor, COMPONENT_API_VERSION)) {
    return B8G_ERR_INVALID_DESCRIPTOR;
  }
  for (uint32_t i = 0u; i < B8G_KERNEL_MAX_TASKS; ++i) {
    b8g_task_t *t = &k->tasks[i];
    if (task_is_live(t)) continue;
    t->arena.state = B8G_TASK_STATE_LIVE;
    t->arena.consumers = 1u;
    t->arena.generation += 1u;
    t->descriptor = descriptor;
    if (out_task_id != NULL) *out_task_id = t->arena.task_id;
    return B8G_OK;
  }
  return B8G_ERR_NO_FREE_TASK;
}

b8g_err_t b8g_kernel_grant(b8g_kernel_t *k, uint32_t task_id,
                           b8g_cap_handler_fn handler, void *ctx,
                           uint64_t lock, uint64_t mask, uint32_t *out_slot) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  if (handler == NULL) return B8G_ERR_NO_FREE_SLOT;
  for (uint32_t i = 1u; i < B8G_KERNEL_MAX_CAPS; ++i) {
    if (t->caps[i].live) continue;
    t->caps[i].handler = handler;
    t->caps[i].ctx = ctx;
    t->caps[i].lock = lock;
    t->caps[i].mask = mask;
    t->caps[i].live = true;
    if (out_slot != NULL) *out_slot = i;
    return B8G_OK;
  }
  return B8G_ERR_NO_FREE_SLOT;
}

b8g_err_t b8g_kernel_materialize(b8g_kernel_t *k, const b8g_task_spec_t *spec,
                                 uint32_t *out_slots, uint32_t out_slots_len,
                                 uint32_t *out_task_id) {
  if (k == NULL || spec == NULL) return B8G_ERR_INVALID_SPEC;
  if (!b8g_vtable_is_compatible(&spec->header, B8G_TASK_SPEC_ABI_VERSION,
                                (uint32_t)sizeof(b8g_task_spec_t), 0u)) {
    return B8G_ERR_INVALID_SPEC;
  }
  if (spec->descriptor != NULL &&
      !b8g_module_descriptor_is_valid(spec->descriptor, COMPONENT_API_VERSION)) {
    return B8G_ERR_INVALID_DESCRIPTOR;
  }
  uint32_t count = spec->cap_count;
  if (count > 0u && spec->caps == NULL) return B8G_ERR_INVALID_SPEC;
  if (count >= B8G_KERNEL_MAX_CAPS) return B8G_ERR_NO_FREE_SLOT;
  if (out_slots != NULL && out_slots_len < count) return B8G_ERR_INVALID_SPEC;

  /* Phase 1: validate all cap specs and resolve slots before mutating kernel. */
  bool used[B8G_KERNEL_MAX_CAPS];
  uint32_t resolved[B8G_KERNEL_MAX_CAPS];
  for (uint32_t i = 0u; i < B8G_KERNEL_MAX_CAPS; ++i) {
    used[i] = false;
    resolved[i] = 0u;
  }
  used[0] = true; /* slot 0 is always the null capability */

  for (uint32_t i = 0u; i < count; ++i) {
    const b8g_cap_spec_t *cs = &spec->caps[i];
    if (cs->handler == NULL || cs->flags != 0u) return B8G_ERR_INVALID_SPEC;
    if (cs->slot != 0u) {
      if (cs->slot >= B8G_KERNEL_MAX_CAPS) return B8G_ERR_NO_FREE_SLOT;
      if (used[cs->slot]) return B8G_ERR_DUPLICATE_SLOT;
      used[cs->slot] = true;
      resolved[i] = cs->slot;
    }
  }
  for (uint32_t i = 0u; i < count; ++i) {
    if (spec->caps[i].slot == 0u) {
      uint32_t chosen = 0u;
      for (uint32_t s = 1u; s < B8G_KERNEL_MAX_CAPS; ++s) {
        if (!used[s]) {
          used[s] = true;
          chosen = s;
          break;
        }
      }
      if (chosen == 0u) return B8G_ERR_NO_FREE_SLOT;
      resolved[i] = chosen;
    }
  }

  b8g_task_t *target = NULL;
  for (uint32_t i = 0u; i < B8G_KERNEL_MAX_TASKS; ++i) {
    if (!task_is_live(&k->tasks[i])) {
      target = &k->tasks[i];
      break;
    }
  }
  if (target == NULL) return B8G_ERR_NO_FREE_TASK;

  /* Phase 2: commit atomically (cannot fail). */
  target->arena.state = B8G_TASK_STATE_LIVE;
  target->arena.consumers = (spec->initial_consumers == 0u) ? 1u : spec->initial_consumers;
  target->arena.generation += 1u;
  target->descriptor = spec->descriptor;
  for (uint32_t i = 0u; i < count; ++i) {
    uint32_t slot = resolved[i];
    target->caps[slot].handler = spec->caps[i].handler;
    target->caps[slot].ctx = spec->caps[i].ctx;
    target->caps[slot].lock = spec->caps[i].lock;
    target->caps[slot].mask = spec->caps[i].required_mask;
    target->caps[slot].live = true;
    if (out_slots != NULL) out_slots[i] = slot;
  }
  if (out_task_id != NULL) *out_task_id = target->arena.task_id;
  return B8G_OK;
}

b8g_err_t b8g_kernel_submit(b8g_kernel_t *k, uint32_t task_id,
                            const b8g_ring_entry_t *entry) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  if (entry == NULL) return B8G_ERR_INVALID_SPEC;
  if (task_sq_len(t) >= B8G_KERNEL_RING_ENTRIES) return B8G_ERR_RING_FULL;
  t->sq[t->arena.sq_tail & RING_MASK] = *entry;
  t->arena.sq_tail += 1u;
  return B8G_OK;
}

bool b8g_kernel_pop_completion(b8g_kernel_t *k, uint32_t task_id,
                               b8g_ring_entry_t *out_entry) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL || out_entry == NULL || task_cq_len(t) == 0u) return false;
  *out_entry = t->cq[t->arena.cq_head & RING_MASK];
  t->arena.cq_head += 1u;
  return true;
}

bool b8g_kernel_step(b8g_kernel_t *k) {
  if (k == NULL) return false;
  for (uint32_t n = 0u; n < B8G_KERNEL_MAX_TASKS; ++n) {
    uint32_t idx = (k->cursor + n) % B8G_KERNEL_MAX_TASKS;
    b8g_task_t *t = &k->tasks[idx];
    if (!task_is_live(t) || task_sq_len(t) == 0u ||
        task_cq_len(t) >= B8G_KERNEL_RING_ENTRIES) {
      continue;
    }
    b8g_ring_entry_t e = t->sq[t->arena.sq_head & RING_MASK];
    t->arena.sq_head += 1u;
    e.status = dispatch_entry(k, t, &e);
    t->cq[t->arena.cq_tail & RING_MASK] = e;
    t->arena.cq_tail += 1u;
    k->cursor = (idx + 1u) % B8G_KERNEL_MAX_TASKS;
    return true;
  }
  return false;
}

size_t b8g_kernel_run(b8g_kernel_t *k, size_t budget) {
  size_t done = 0u;
  while (done < budget && b8g_kernel_step(k)) ++done;
  return done;
}

b8g_err_t b8g_kernel_kick(b8g_kernel_t *k, uint32_t task_id, uint32_t max_ops,
                          uint32_t *out_done) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  uint32_t done = 0u;
  while (done < max_ops && task_sq_len(t) > 0u &&
         task_cq_len(t) < B8G_KERNEL_RING_ENTRIES) {
    b8g_ring_entry_t e = t->sq[t->arena.sq_head & RING_MASK];
    t->arena.sq_head += 1u;
    e.status = dispatch_entry(k, t, &e);
    t->cq[t->arena.cq_tail & RING_MASK] = e;
    t->arena.cq_tail += 1u;
    ++done;
  }
  if (out_done != NULL) *out_done = done;
  return B8G_OK;
}

b8g_err_t b8g_kernel_kick_ring(b8g_kernel_t *k, uint32_t task_id,
                               b8g_task_arena_t *ext_arena,
                               const b8g_ring_entry_t *sq,
                               b8g_ring_entry_t *cq, uint32_t ring_cap,
                               uint32_t max_ops, uint32_t *out_done) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  if (ext_arena == NULL || sq == NULL || cq == NULL) return B8G_ERR_INVALID_RING;
  if (ext_arena->magic != B8G_ARENA_MAGIC_V3 ||
      ext_arena->abi_version != B8G_ARENA_VERSION) {
    return B8G_ERR_INVALID_RING;
  }
  if (ring_cap == 0u || (ring_cap & (ring_cap - 1u)) != 0u) {
    return B8G_ERR_INVALID_RING;
  }

  uint32_t ext_mask = ring_cap - 1u;
  uint32_t done = 0u;
  while (done < max_ops) {
    uint32_t sq_len = (uint32_t)(ext_arena->sq_tail - ext_arena->sq_head);
    uint32_t cq_len = (uint32_t)(ext_arena->cq_tail - ext_arena->cq_head);
    if (sq_len == 0u || cq_len >= ring_cap) break;

    b8g_ring_entry_t e = sq[ext_arena->sq_head & ext_mask];
    ext_arena->sq_head += 1u;
    e.status = dispatch_entry(k, t, &e);
    cq[ext_arena->cq_tail & ext_mask] = e;
    ext_arena->cq_tail += 1u;
    ++done;
  }
  ext_arena->dispatched = t->arena.dispatched;
  ext_arena->refused = t->arena.refused;
  if (out_done != NULL) *out_done = done;
  return B8G_OK;
}

size_t b8g_kernel_notify_revoked(b8g_kernel_t *k, uint64_t lock) {
  if (k == NULL) return 0u;
  size_t dropped = 0u;
  for (uint32_t i = 0u; i < B8G_KERNEL_MAX_TASKS; ++i) {
    b8g_task_t *t = &k->tasks[i];
    if (!task_is_live(t)) continue;
    for (uint32_t s = 1u; s < B8G_KERNEL_MAX_CAPS; ++s) {
      if (t->caps[s].live && t->caps[s].lock == lock) {
        zero_bytes(&t->caps[s], sizeof(t->caps[s]));
        ++dropped;
      }
    }
  }
  return dropped;
}

b8g_err_t b8g_kernel_retain(b8g_kernel_t *k, uint32_t task_id) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  t->arena.consumers += 1u;
  return B8G_OK;
}

b8g_err_t b8g_kernel_release(b8g_kernel_t *k, uint32_t task_id) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  t->arena.consumers -= 1u;
  if (t->arena.consumers != 0u) return B8G_OK;

  uint32_t gen = t->arena.generation + 1u;
  reset_task(t, task_id, gen);
  if (k->guard != NULL && k->guard->on_unloaded != NULL) {
    k->guard->on_unloaded(k->guard->ctx, task_id, gen);
  }
  return B8G_OK;
}

b8g_err_t b8g_kernel_rollback(b8g_kernel_t *k, uint32_t task_id, int32_t *out_rc) {
  b8g_task_t *t = live_task(k, task_id);
  if (t == NULL) return B8G_ERR_NO_SUCH_TASK;
  if (k->guard == NULL || k->guard->rollback == NULL) return B8G_ERR_NO_ROLLBACK;
  int32_t rc = k->guard->rollback(k->guard->ctx, task_id, &t->arena, sizeof(t->arena));
  if (out_rc != NULL) *out_rc = rc;
  return B8G_OK;
}

const b8g_task_arena_t *b8g_kernel_arena(const b8g_kernel_t *k, uint32_t task_id) {
  if (k == NULL || task_id >= B8G_KERNEL_MAX_TASKS) return NULL;
  const b8g_task_t *t = &k->tasks[task_id];
  return task_is_live(t) ? &t->arena : NULL;
}
