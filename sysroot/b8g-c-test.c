/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-c-test.c - Pure sysroot test (depends ONLY on kernel/ + sysroot/).
 * Proves all 5 native B8G-SI verbs over Mode B ring with zero WASI/POSIX deps.
 */
#include <assert.h>
#include <stdio.h>

#include "b8g-kernel.h"
#include "b8g-c.h"

typedef struct host_kick_ctx {
  b8g_si_host_t *si;
  b8g_task_arena_t *ext_arena;
  b8g_ring_entry_t *sq;
  b8g_ring_entry_t *cq;
  uint32_t cap;
} host_kick_ctx_t;

static uint32_t host_kick(void *ctx, uint32_t max_ops) {
  host_kick_ctx_t *h = (host_kick_ctx_t *)ctx;
  uint32_t done = 0u;
  (void)b8g_si_kick_ring(h->si, h->ext_arena, h->sq, h->cq, h->cap, max_ops, &done);
  return done;
}

static uint32_t allow_all_gate(void *ctx, uint64_t lock, uint64_t mask) {
  (void)ctx;
  (void)lock;
  (void)mask;
  return B8G_GATE_ALLOW;
}

static uint64_t fixed_clock(void) { return 123456789ULL; }

int main(void) {
  b8g_guard_vtable_t guard = {0};
  b8g_vtable_header_init(&guard.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(guard), 0u, 0u, 0u);
  guard.gate = allow_all_gate;

  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &guard) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t guest_mem[64] = {0};
  uint8_t out_buf[32] = {0};
  const uint8_t cas_data[] = "cas-blob-v11";
  b8g_si_blob_t blob = b8g_si_blob_make(cas_data, 12u);
  b8g_si_stream_t stdout_stream = b8g_si_stream_make(out_buf, sizeof(out_buf));

  b8g_si_host_t si;
  b8g_si_host_init(&si, &k, task, guest_mem, sizeof(guest_mem));

  uint32_t slot_blob = 0u, slot_out = 0u, slot_time = 0u, slot_ent = 0u, slot_rel = 0u;
  assert(b8g_si_grant_blob(&si, &blob, 1u, B8G_SI_CAP_CAS_READ, &slot_blob) == B8G_OK);
  assert(b8g_si_grant_stream(&si, &stdout_stream, 2u, B8G_SI_CAP_STREAM_PUSH, &slot_out) == B8G_OK);
  assert(b8g_si_grant_time(&si, fixed_clock, 3u, B8G_SI_CAP_TIME, &slot_time) == B8G_OK);
  assert(b8g_si_grant_entropy(&si, 77u, 4u, B8G_SI_CAP_ENTROPY, &slot_ent) == B8G_OK);
  assert(b8g_si_grant_release(&si, 5u, B8G_SI_CAP_RELEASE, &slot_rel) == B8G_OK);

  b8g_task_arena_t ext_arena = {0};
  ext_arena.magic = B8G_ARENA_MAGIC_V3;
  ext_arena.abi_version = B8G_ARENA_VERSION;
  b8g_ring_entry_t sq[8] = {0}, cq[8] = {0};

  host_kick_ctx_t kctx = { &si, &ext_arena, sq, cq, 8u };
  b8g_c_ctx_t c = {
      .arena = &ext_arena, .sq = sq, .cq = cq, .ring_mask = 7u,
      .kick = host_kick, .kick_ctx = &kctx,
      .slot_stdout = slot_out,
      .slot_time = slot_time,
      .slot_entropy = slot_ent,
      .slot_release = slot_rel,
  };

  /* 1. CAS_READ immutable blob (and verify push on blob is rejected as READONLY) */
  assert(b8g_c_cas_read(&c, slot_blob, 0u, 12u) == 12);
  assert(b8g_memcmp(guest_mem, "cas-blob-v11", 12u) == 0);
  assert(b8g_c_stream_push(&c, slot_blob, 0u, 4u) == -(int64_t)(B8G_STATUS_USER + B8G_SI_ERR_READONLY));

  /* 2. STREAM_PUSH */
  const char *msg = "hello b8g-si";
  size_t n = b8g_strlen(msg);
  b8g_memcpy(guest_mem, msg, n);
  assert(b8g_c_stream_push(&c, c.slot_stdout, 0u, (uint32_t)n) == (int64_t)n);
  assert(b8g_memcmp(stdout_stream.buf, msg, n) == 0);

  /* 3. TIME_NOW + 4. ENTROPY + 5. RELEASE (unloads task) */
  assert(b8g_c_time_ns(&c) == 123456789ULL);
  assert(b8g_c_entropy(&c, 32u, 16u) == B8G_STATUS_OK);
  assert(b8g_c_release(&c, 0u) == B8G_STATUS_OK);
  assert(si.released && si.release_code == 0u);
  assert(b8g_kernel_arena(&k, task) == NULL);

  puts("b8g-c-test: all 5 native B8G-SI verbs passed (zero WASI/POSIX deps).");
  return 0;
}
