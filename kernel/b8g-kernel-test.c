/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-kernel-test.c - Host unit tests for the freestanding C11 B8G microkernel.
 *
 * Build & run with LLVM/Clang:
 *   clang -std=c11 -Wall -Wextra -Wpedantic -Werror -I. b8g-kernel.c b8g-kernel-test.c -o b8g-kernel-test.exe
 *   ./b8g-kernel-test.exe
 */
#include <assert.h>
#include <stdalign.h>
#include <stdio.h>
#include <string.h>

#include "b8g-kernel.h"

typedef struct test_guard_state {
  uint64_t revoked_lock;
  uint64_t deny_lock;
  uint32_t unloaded_task;
  uint32_t unloaded_gen;
  uint32_t rollbacks;
} test_guard_state_t;

static uint32_t test_gate(void *ctx, uint64_t lock, uint64_t mask) {
  (void)mask;
  test_guard_state_t *st = (test_guard_state_t *)ctx;
  if (lock == st->revoked_lock && lock != 0u) return B8G_GATE_REVOKED;
  if (lock == st->deny_lock && lock != 0u) return B8G_GATE_DENY;
  return B8G_GATE_ALLOW;
}

static void test_unloaded(void *ctx, uint32_t task_id, uint32_t generation) {
  test_guard_state_t *st = (test_guard_state_t *)ctx;
  st->unloaded_task = task_id;
  st->unloaded_gen = generation;
}

static int32_t test_rollback(void *ctx, uint32_t task_id, void *arena_ptr, size_t size) {
  (void)task_id;
  test_guard_state_t *st = (test_guard_state_t *)ctx;
  const b8g_task_arena_t *a = (const b8g_task_arena_t *)arena_ptr;
  st->rollbacks += 1u;
  return (a->magic == B8G_ARENA_MAGIC_V3 && size == sizeof(b8g_task_arena_t)) ? 0 : -1;
}

static uint32_t add_handler(void *ctx, b8g_ring_entry_t *e, void *arena_ptr) {
  (void)ctx;
  (void)arena_ptr;
  e->tag[0] += e->tag[1];
  return B8G_STATUS_USER + e->opcode;
}

static b8g_guard_vtable_t make_guard(test_guard_state_t *st) {
  b8g_guard_vtable_t g;
  memset(&g, 0, sizeof(g));
  b8g_vtable_header_init(&g.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(b8g_guard_vtable_t), 0u, 0u, 0u);
  g.ctx = st;
  g.gate = test_gate;
  g.on_unloaded = test_unloaded;
  g.rollback = test_rollback;
  return g;
}

static b8g_ring_entry_t entry_for(uint32_t slot, uint16_t opcode, uint64_t a, uint64_t b) {
  b8g_ring_entry_t e;
  memset(&e, 0, sizeof(e));
  e.cap_handle = slot;
  e.opcode = opcode;
  e.tag[0] = a;
  e.tag[1] = b;
  return e;
}

static void test_layouts(void) {
  assert(sizeof(b8g_task_arena_t) == 64u);
  assert(alignof(b8g_task_arena_t) == 64u);
  assert(sizeof(b8g_ring_entry_t) == 64u);
  assert(offsetof(b8g_ring_entry_t, status) == 28u);
  assert(offsetof(b8g_ring_entry_t, tag) == 48u);
  assert(offsetof(b8g_task_arena_t, sq_tail) == 20u);
  assert(offsetof(b8g_guard_vtable_t, header) == 0u);
}

static void test_dispatch(void) {
  test_guard_state_t st = {0};
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);

  uint32_t t = 0u, slot = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xAu, 1u, &slot) == B8G_OK);
  assert(slot >= 1u);

  b8g_ring_entry_t req = entry_for(slot, 2u, 40u, 2u), res;
  assert(b8g_kernel_submit(&k, t, &req) == B8G_OK);
  assert(b8g_kernel_run(&k, 16u) == 1u);
  assert(b8g_kernel_pop_completion(&k, t, &res));
  assert(res.status == B8G_STATUS_USER + 2u);
  assert(res.tag[0] == 42u);
  assert(b8g_kernel_arena(&k, t)->dispatched == 1u);
}

static void test_fail_closed(void) {
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, NULL) == B8G_OK);
  uint32_t t = 0u, slot = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xAu, 0u, &slot) == B8G_OK);

  b8g_ring_entry_t e0 = entry_for(slot, 0u, 1u, 1u);
  b8g_ring_entry_t e1 = entry_for(0u, 0u, 1u, 1u);
  b8g_ring_entry_t e2 = entry_for(3u, 0u, 1u, 1u);
  assert(b8g_kernel_submit(&k, t, &e0) == B8G_OK);
  assert(b8g_kernel_submit(&k, t, &e1) == B8G_OK);
  assert(b8g_kernel_submit(&k, t, &e2) == B8G_OK);
  assert(b8g_kernel_run(&k, 16u) == 3u);

  b8g_ring_entry_t r;
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_DENIED);
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_NO_CAP);
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_NO_CAP);
  assert(b8g_kernel_arena(&k, t)->refused == 3u);
}

static void test_deny_and_revoke(void) {
  test_guard_state_t st = { .revoked_lock = 0xEu, .deny_lock = 0xDu };
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  uint32_t t = 0u, denied = 0u, revoked = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xDu, 0u, &denied) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xEu, 0u, &revoked) == B8G_OK);

  b8g_ring_entry_t ed = entry_for(denied, 0u, 1u, 1u);
  b8g_ring_entry_t er = entry_for(revoked, 0u, 1u, 1u);
  assert(b8g_kernel_submit(&k, t, &ed) == B8G_OK);
  assert(b8g_kernel_submit(&k, t, &er) == B8G_OK);
  assert(b8g_kernel_submit(&k, t, &er) == B8G_OK);
  b8g_kernel_run(&k, 16u);

  b8g_ring_entry_t r;
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_DENIED);
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_REVOKED);
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_NO_CAP);

  st.deny_lock = 0u;
  b8g_ring_entry_t ed2 = entry_for(denied, 1u, 1u, 1u);
  assert(b8g_kernel_submit(&k, t, &ed2) == B8G_OK);
  b8g_kernel_run(&k, 16u);
  assert(b8g_kernel_pop_completion(&k, t, &r) && r.status == B8G_STATUS_USER + 1u);
}

static void test_eager_cross_task_revoke(void) {
  test_guard_state_t st = {0};
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  uint32_t a = 0u, b = 0u, sa = 0u, sb = 0u, s_keep = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &a) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &b) == B8G_OK);
  assert(b8g_kernel_grant(&k, a, add_handler, NULL, 0x77u, 0u, &sa) == B8G_OK);
  assert(b8g_kernel_grant(&k, b, add_handler, NULL, 0x77u, 0u, &sb) == B8G_OK);
  assert(b8g_kernel_grant(&k, b, add_handler, NULL, 0x78u, 0u, &s_keep) == B8G_OK);

  assert(b8g_kernel_notify_revoked(&k, 0x77u) == 2u);
  b8g_ring_entry_t ea = entry_for(sa, 0u, 0u, 0u), eb = entry_for(sb, 0u, 0u, 0u), r;
  assert(b8g_kernel_submit(&k, a, &ea) == B8G_OK);
  assert(b8g_kernel_submit(&k, b, &eb) == B8G_OK);
  b8g_kernel_run(&k, 16u);
  assert(b8g_kernel_pop_completion(&k, a, &r) && r.status == B8G_STATUS_NO_CAP);
  assert(b8g_kernel_pop_completion(&k, b, &r) && r.status == B8G_STATUS_NO_CAP);
}

static void test_unload_and_generation(void) {
  test_guard_state_t st = { .unloaded_task = 0xFFFFFFFFu };
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  uint32_t t = 0u, slot = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  uint32_t gen0 = b8g_kernel_arena(&k, t)->generation;
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 1u, 0u, &slot) == B8G_OK);
  assert(b8g_kernel_retain(&k, t) == B8G_OK);

  b8g_ring_entry_t e = entry_for(slot, 0u, 0u, 0u), r;
  assert(b8g_kernel_submit(&k, t, &e) == B8G_OK);
  assert(b8g_kernel_release(&k, t) == B8G_OK);
  assert(b8g_kernel_arena(&k, t) != NULL);
  assert(b8g_kernel_release(&k, t) == B8G_OK);
  assert(b8g_kernel_arena(&k, t) == NULL);
  assert(b8g_kernel_run(&k, 16u) == 0u);
  assert(st.unloaded_task == t && st.unloaded_gen == gen0 + 1u);

  uint32_t t2 = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t2) == B8G_OK && t2 == t);
  assert(b8g_kernel_arena(&k, t2)->generation != gen0);
  assert(b8g_kernel_submit(&k, t2, &e) == B8G_OK);
  b8g_kernel_run(&k, 16u);
  assert(b8g_kernel_pop_completion(&k, t2, &r) && r.status == B8G_STATUS_NO_CAP);
}

static void test_round_robin_and_backpressure(void) {
  test_guard_state_t st = {0};
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  uint32_t a = 0u, b = 0u, sa = 0u, sb = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &a) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &b) == B8G_OK);
  assert(b8g_kernel_grant(&k, a, add_handler, NULL, 1u, 0u, &sa) == B8G_OK);
  assert(b8g_kernel_grant(&k, b, add_handler, NULL, 1u, 0u, &sb) == B8G_OK);

  for (uint32_t i = 0u; i < B8G_KERNEL_RING_ENTRIES; ++i) {
    b8g_ring_entry_t ea = entry_for(sa, 0u, i, 0u), eb = entry_for(sb, 0u, i, 0u);
    assert(b8g_kernel_submit(&k, a, &ea) == B8G_OK);
    assert(b8g_kernel_submit(&k, b, &eb) == B8G_OK);
  }
  b8g_ring_entry_t extra = entry_for(sa, 0u, 9u, 0u);
  assert(b8g_kernel_submit(&k, a, &extra) == B8G_ERR_RING_FULL);

  assert(b8g_kernel_step(&k));
  assert(b8g_kernel_step(&k));
  assert(b8g_kernel_arena(&k, a)->cq_tail == 1u);
  assert(b8g_kernel_arena(&k, b)->cq_tail == 1u);
  b8g_kernel_run(&k, B8G_KERNEL_RING_ENTRIES * 4u);
  assert(!b8g_kernel_step(&k));
}

static void test_versioning_and_rollback(void) {
  test_guard_state_t st = {0};
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;

  g.header.abi_version = 2u;
  assert(b8g_kernel_init(&k, &g) == B8G_ERR_INCOMPATIBLE_GUARD);
  g.header.abi_version = B8G_GUARD_ABI_VERSION;
  g.gate = NULL;
  assert(b8g_kernel_init(&k, &g) == B8G_ERR_INCOMPATIBLE_GUARD);
  g.gate = test_gate;
  g.header.abi_version = 9u;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);

  component_module_descriptor_t bad = { 0x1234u, 2u, NULL };
  assert(b8g_kernel_spawn(&k, &bad, NULL) == B8G_ERR_INVALID_DESCRIPTOR);

  uint32_t t = 0u;
  int32_t rc = -1;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  assert(b8g_kernel_rollback(&k, t, &rc) == B8G_OK && rc == 0 && st.rollbacks == 1u);
}

static void test_mode_b_kick_ring(void) {
  test_guard_state_t st = { .deny_lock = 0xDu };
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  uint32_t t = 0u, ok_slot = 0u, deny_slot = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &t) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xAu, 0u, &ok_slot) == B8G_OK);
  assert(b8g_kernel_grant(&k, t, add_handler, NULL, 0xDu, 0u, &deny_slot) == B8G_OK);

  b8g_task_arena_t ext_arena;
  memset(&ext_arena, 0, sizeof(ext_arena));
  ext_arena.magic = B8G_ARENA_MAGIC_V3;
  ext_arena.abi_version = B8G_ARENA_VERSION;
  b8g_ring_entry_t sq[8], cq[8];
  memset(sq, 0, sizeof(sq));
  memset(cq, 0, sizeof(cq));

  b8g_ring_entry_t e0 = entry_for(ok_slot, 1u, 10u, 5u);
  b8g_ring_entry_t e1 = entry_for(deny_slot, 2u, 1u, 1u);
  b8g_ring_entry_t e2 = entry_for(ok_slot, 3u, 20u, 22u);
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e0));
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e1));
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e2));

  uint32_t done = 0u;
  assert(b8g_kernel_kick_ring(&k, t, &ext_arena, sq, cq, 8u, 8u, &done) == B8G_OK);
  assert(done == 3u && ext_arena.dispatched == 2u && ext_arena.refused == 1u);

  b8g_ring_entry_t out;
  assert(b8g_ring_cq_pop(&ext_arena, cq, 7u, &out) && out.tag[0] == 15u);
  assert(b8g_ring_cq_pop(&ext_arena, cq, 7u, &out) && out.status == B8G_STATUS_DENIED);
  assert(b8g_ring_cq_pop(&ext_arena, cq, 7u, &out) && out.tag[0] == 42u);
  assert(!b8g_ring_cq_pop(&ext_arena, cq, 7u, &out));
}

static void test_declarative_materialize(void) {
  test_guard_state_t st = {0};
  b8g_guard_vtable_t g = make_guard(&st);
  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);

  static const b8g_cap_spec_t kCaps[2] = {
      { 2u, 0u, add_handler, NULL, 0x10u, 1u },
      { 0u, 0u, add_handler, NULL, 0x20u, 2u },
  };
  static const b8g_task_spec_t kSpec = {
      B8G_TASK_SPEC_HEADER_INIT(0u, 0u), NULL, kCaps, 2u, 2u,
  };

  uint32_t slots[2] = {0}, t = 99u;
  assert(b8g_kernel_materialize(&k, &kSpec, slots, 2u, &t) == B8G_OK);
  assert(t == 0u && slots[0] == 2u && slots[1] == 1u);
  assert(b8g_kernel_arena(&k, t)->consumers == 2u);

  b8g_ring_entry_t req = entry_for(2u, 1u, 30u, 12u), res;
  assert(b8g_kernel_submit(&k, t, &req) == B8G_OK);
  b8g_kernel_run(&k, 4u);
  assert(b8g_kernel_pop_completion(&k, t, &res) && res.tag[0] == 42u);

  static const b8g_cap_spec_t kDupCaps[2] = {
      { 1u, 0u, add_handler, NULL, 1u, 0u },
      { 1u, 0u, add_handler, NULL, 2u, 0u },
  };
  b8g_task_spec_t bad = kSpec;
  bad.caps = kDupCaps;
  assert(b8g_kernel_materialize(&k, &bad, NULL, 0u, NULL) == B8G_ERR_DUPLICATE_SLOT);
  assert(b8g_kernel_arena(&k, 1u) == NULL);
}

int main(void) {
  test_layouts();
  test_dispatch();
  test_fail_closed();
  test_deny_and_revoke();
  test_eager_cross_task_revoke();
  test_unload_and_generation();
  test_round_robin_and_backpressure();
  test_versioning_and_rollback();
  test_mode_b_kick_ring();
  test_declarative_materialize();
  puts("b8g-kernel-test: all 10 C11 suites passed.");
  return 0;
}
