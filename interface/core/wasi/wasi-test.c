/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * wasi-test.c - Pure C11 tests for WASI Preview 1 mapped on top of B8G-SI.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "wasi-host.h"

typedef struct lattice_guard {
  uint64_t allowed_caps;
  uint32_t unloaded;
} lattice_guard_t;

static uint32_t lattice_gate(void *ctx, uint64_t lock, uint64_t mask) {
  (void)lock;
  lattice_guard_t *p = (lattice_guard_t *)ctx;
  bool ok = ((p->allowed_caps & mask) ^ mask) == 0u;
  return ok ? B8G_GATE_ALLOW : B8G_GATE_DENY;
}

static void lattice_unloaded(void *ctx, uint32_t task_id, uint32_t generation) {
  (void)task_id;
  (void)generation;
  ((lattice_guard_t *)ctx)->unloaded += 1u;
}

static b8g_guard_vtable_t make_lattice_vt(lattice_guard_t *p) {
  b8g_guard_vtable_t vt;
  memset(&vt, 0, sizeof(vt));
  b8g_vtable_header_init(&vt.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(vt), 0u, 0u, 0u);
  vt.ctx = p;
  vt.gate = lattice_gate;
  vt.on_unloaded = lattice_unloaded;
  return vt;
}

static uint64_t fake_clock(void) { return 1700000000000000000ULL; }

static void test_zero_ambient(void) {
  lattice_guard_t p = { .allowed_caps = ~0ULL, .unloaded = 0u };
  b8g_guard_vtable_t vt = make_lattice_vt(&p);
  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t mem[64] = {0};
  b8g_wasi_t w;
  b8g_wasi_init(&w, &k, task, mem, sizeof(mem));

  assert(b8g_wasi_fd_write(&w, 1u, 0u, 4u).err == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_fd_read(&w, 3u, 0u, 4u).err == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_clock_time_get(&w).err == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_random_get(&w, 0u, 8u) == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_proc_exit(&w, 0u) == B8G_WASI_ENOTCAPABLE);
}

static void test_fine_grained_grants(void) {
  lattice_guard_t p = {
      .allowed_caps = B8G_WASI_CAP_STDOUT | B8G_WASI_CAP_CLOCK_MONO |
                      B8G_WASI_CAP_RANDOM | B8G_WASI_CAP_FS_READ | B8G_WASI_CAP_FS_WRITE,
      .unloaded = 0u
  };
  b8g_guard_vtable_t vt = make_lattice_vt(&p);
  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t mem[128] = {0};
  b8g_wasi_t w;
  b8g_wasi_init(&w, &k, task, mem, sizeof(mem));

  uint8_t out_buf[64] = {0}, rw_buf[32] = {0};
  const uint8_t ro_data[] = "readonly-config";
  b8g_si_stream_t s_out = b8g_si_stream_make(out_buf, sizeof(out_buf));
  b8g_si_blob_t b_ro = b8g_si_blob_make(ro_data, 15u);
  b8g_si_stream_t s_rw = b8g_si_stream_make(rw_buf, sizeof(rw_buf));

  assert(b8g_wasi_grant_stdout(&w, &s_out, 0x101u) == B8G_OK);
  assert(b8g_wasi_grant_ro_blob(&w, 3u, &b_ro, 0x102u) == B8G_OK);
  assert(b8g_wasi_grant_rw_stream(&w, 4u, &s_rw, 0x103u) == B8G_OK);
  assert(b8g_wasi_grant_clock(&w, fake_clock, 0x104u) == B8G_OK);
  assert(b8g_wasi_grant_random(&w, 42u, 0x105u) == B8G_OK);

  memcpy(mem, "hello wasi", 10u);
  b8g_wasi_io_result_t wr = b8g_wasi_fd_write(&w, 1u, 0u, 10u);
  assert(wr.err == B8G_WASI_ESUCCESS && wr.bytes == 10u);
  assert(memcmp(s_out.buf, "hello wasi", 10u) == 0);

  b8g_wasi_io_result_t rr = b8g_wasi_fd_read(&w, 3u, 32u, 15u);
  assert(rr.err == B8G_WASI_ESUCCESS && rr.bytes == 15u);
  assert(memcmp(mem + 32, "readonly-config", 15u) == 0);
  assert(b8g_wasi_fd_write(&w, 3u, 0u, 4u).err == B8G_WASI_EROFS);

  assert(b8g_wasi_fd_write(&w, 4u, 0u, 10u).err == B8G_WASI_ESUCCESS);
  b8g_wasi_io_result_t rr2 = b8g_wasi_fd_read(&w, 4u, 64u, 10u);
  assert(rr2.err == B8G_WASI_ESUCCESS && memcmp(mem + 64, "hello wasi", 10u) == 0);

  b8g_wasi_clock_result_t clk = b8g_wasi_clock_time_get(&w);
  assert(clk.err == B8G_WASI_ESUCCESS && clk.timestamp_ns == 1700000000000000000ULL);
  assert(b8g_wasi_random_get(&w, 96u, 16u) == B8G_WASI_ESUCCESS);
  bool nonzero = false;
  for (size_t i = 96u; i < 112u; ++i) {
    if (mem[i] != 0u) nonzero = true;
  }
  assert(nonzero);
  assert(b8g_wasi_fd_write(&w, 1u, 120u, 32u).err == B8G_WASI_EFAULT);
}

static void test_revoke_and_exit(void) {
  lattice_guard_t p = {
      .allowed_caps = B8G_WASI_CAP_STDOUT | B8G_WASI_CAP_FS_READ | B8G_WASI_CAP_EXIT,
      .unloaded = 0u
  };
  b8g_guard_vtable_t vt = make_lattice_vt(&p);
  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t mem[32];
  memset(mem, 'A', sizeof(mem));
  b8g_wasi_t w;
  b8g_wasi_init(&w, &k, task, mem, sizeof(mem));

  uint8_t out_buf[32] = {0};
  const uint8_t ro_data[] = "secret";
  b8g_si_stream_t s_out = b8g_si_stream_make(out_buf, sizeof(out_buf));
  b8g_si_blob_t b_ro = b8g_si_blob_make(ro_data, 6u);
  assert(b8g_wasi_grant_stdout(&w, &s_out, 0x201u) == B8G_OK);
  assert(b8g_wasi_grant_ro_blob(&w, 3u, &b_ro, 0x202u) == B8G_OK);
  assert(b8g_wasi_grant_exit(&w, 0x203u) == B8G_OK);

  p.allowed_caps &= ~B8G_WASI_CAP_STDOUT;
  assert(b8g_wasi_fd_write(&w, 1u, 0u, 1u).err == B8G_WASI_EACCES);
  p.allowed_caps |= B8G_WASI_CAP_STDOUT;
  assert(b8g_wasi_fd_write(&w, 1u, 0u, 1u).err == B8G_WASI_ESUCCESS);

  assert(b8g_kernel_notify_revoked(&k, 0x202u) == 1u);
  assert(b8g_wasi_fd_read(&w, 3u, 0u, 4u).err == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_fd_write(&w, 1u, 0u, 1u).err == B8G_WASI_ESUCCESS);

  assert(b8g_wasi_proc_exit(&w, 0u) == B8G_WASI_ESUCCESS);
  assert(w.si.released && w.si.release_code == 0u && p.unloaded == 1u);
  assert(b8g_kernel_arena(&k, task) == NULL);
}

static void test_mode_b_batched_wasi(void) {
  lattice_guard_t p = {
      .allowed_caps = B8G_WASI_CAP_STDOUT | B8G_WASI_CAP_CLOCK_MONO |
                      B8G_WASI_CAP_RANDOM | B8G_WASI_CAP_EXIT,
      .unloaded = 0u
  };
  b8g_guard_vtable_t vt = make_lattice_vt(&p);
  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t mem[64] = {0};
  memcpy(mem, "batched!", 8u);
  b8g_wasi_t w;
  b8g_wasi_init(&w, &k, task, mem, sizeof(mem));

  uint8_t out_buf[32] = {0};
  b8g_si_stream_t s_out = b8g_si_stream_make(out_buf, sizeof(out_buf));
  assert(b8g_wasi_grant_stdout(&w, &s_out, 0x301u) == B8G_OK);
  assert(b8g_wasi_grant_clock(&w, fake_clock, 0x302u) == B8G_OK);
  assert(b8g_wasi_grant_random(&w, 99u, 0x303u) == B8G_OK);
  assert(b8g_wasi_grant_exit(&w, 0x304u) == B8G_OK);

  b8g_task_arena_t ext_arena = {0};
  ext_arena.magic = B8G_ARENA_MAGIC_V3;
  ext_arena.abi_version = B8G_ARENA_VERSION;
  b8g_ring_entry_t sq[8] = {0}, cq[8] = {0};

  b8g_ring_entry_t e_clk = { .opcode = B8G_WASI_OP_CLOCK_TIME_GET, .cap_handle = w.clock_slot };
  b8g_ring_entry_t e_rnd = { .opcode = B8G_WASI_OP_RANDOM_GET, .cap_handle = w.random_slot,
                             .payload_off = 16u, .payload_len = 8u };
  b8g_ring_entry_t e_out = { .opcode = B8G_WASI_OP_FD_WRITE, .cap_handle = w.fd_slots[1],
                             .payload_off = 0u, .payload_len = 8u };
  b8g_ring_entry_t e_ext = { .opcode = B8G_WASI_OP_PROC_EXIT, .cap_handle = w.exit_slot };

  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e_clk));
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e_rnd));
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e_out));
  assert(b8g_ring_sq_push(&ext_arena, sq, 7u, &e_ext));

  uint32_t done = 0u;
  assert(b8g_wasi_kick_ring(&w, &ext_arena, sq, cq, 8u, 8u, &done) == B8G_OK);
  assert(done == 4u);
  assert(memcmp(s_out.buf, "batched!", 8u) == 0);
  assert(w.si.released && w.si.release_code == 0u && p.unloaded == 1u);
  assert(b8g_kernel_arena(&k, task) == NULL);

  b8g_ring_entry_t c0;
  assert(b8g_ring_cq_pop(&ext_arena, cq, 7u, &c0) && c0.tag[0] == 1700000000000000000ULL);
}

int main(void) {
  test_zero_ambient();
  test_fine_grained_grants();
  test_revoke_and_exit();
  test_mode_b_batched_wasi();
  puts("wasi-test: all 4 C11 WASI-over-B8G-SI suites passed.");
  return 0;
}
