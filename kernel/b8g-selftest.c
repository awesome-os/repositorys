/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * kernel/b8g-selftest.c — Unified C11 selftest covering all 4 AwesomeOs layers:
 *   1. kernel/b8g-kernel.c  (fail-closed guard, Mode B ring, zero-zombie release)
 *   2. sysroot/b8g-lattice.h (7-axis admissibility, meet, constant-time guard)
 *   3. sysroot/b8g-si.c     (5 native post-POSIX B8G-SI verbs)
 *   4. interface/core/wasi  (WASI Preview 1 projected over B8G-SI)
 *
 * Compile & run:
 *   .\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
 *     -Ikernel -Isysroot/include -Iinterface/core/wasi \
 *     kernel\b8g-kernel.c sysroot\b8g-si.c interface\core\wasi\wasi-host.c \
 *     kernel\b8g-selftest.c -o compiler\out\boot\b8g-selftest.exe
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "b8g-kernel.h"
#include "b8g-lattice.h"
#include "b8g-c.h"
#include "wasi-host.h"

static uint64_t fixed_clock(void) { return 1700000000000000000ULL; }

typedef struct {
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

static void test_lattice_and_kernel(void) {
  b8g_lattice_t host = {0};
  host.boundary  = B8G_BOUNDARY_BAREMETAL;
  host.display   = B8G_DISPLAY_SECTIUM_ART;
  host.lifetime  = B8G_LIFETIME_DAEMON;
  host.transport = B8G_TRANSPORT_ARENA;
  host.locality  = B8G_LOCALITY_PUBLIC_EDGE;
  host.persona   = B8G_PERSONA_DEVOPS;
  host.cap_mask  = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_TIME |
                   B8G_SI_CAP_ENTROPY | B8G_SI_CAP_RELEASE;

  const char *json = "{\"persona\":\"creator\",\"display\":\"interactive\",\"locality\":\"local-ram\",\"lifetime\":\"ephemeral\"}";
  b8g_lattice_t eff = {0};
  uint32_t viol = 0u;
  assert(b8g_lattice_admit_json(&host, json, strlen(json), &eff, &viol));
  assert(viol == B8G_LATTICE_OK);
  assert(eff.persona == B8G_PERSONA_CREATOR);
  assert(eff.locality == B8G_LOCALITY_LOCAL_RAM);

  /* Bad guard rejected; NULL guard allowed at init (fails closed on dispatch) */
  b8g_kernel_t k;
  b8g_guard_vtable_t bad_guard = {0};
  assert(b8g_kernel_init(&k, &bad_guard) == B8G_ERR_INCOMPATIBLE_GUARD);
  assert(b8g_kernel_init(&k, NULL) == B8G_OK);

  /* Guarded kernel + zero-zombie retain/release */
  b8g_lattice_guard_t lg = { .effective = eff, .revoked_lock = 0u, .unloaded_count = 0u };
  b8g_guard_vtable_t vt = b8g_lattice_make_guard(&lg);
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);

  uint32_t task = 0u;
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);
  assert(b8g_kernel_retain(&k, task) == B8G_OK);
  assert(b8g_kernel_release(&k, task) == B8G_OK);
  assert(lg.unloaded_count == 0u);
  assert(b8g_kernel_release(&k, task) == B8G_OK);
  assert(lg.unloaded_count == 1u);
}

static void test_b8g_si_verbs(void) {
  b8g_lattice_guard_t lg = {0};
  lg.effective.cap_mask = ~0ULL;
  b8g_guard_vtable_t vt = b8g_lattice_make_guard(&lg);

  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t guest_mem[64] = {0}, out_buf[32] = {0};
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
      .slot_stdout = slot_out, .slot_time = slot_time,
      .slot_entropy = slot_ent, .slot_release = slot_rel,
  };

  assert(b8g_c_cas_read(&c, slot_blob, 0u, 12u) == 12);
  assert(b8g_memcmp(guest_mem, "cas-blob-v11", 12u) == 0);
  assert(b8g_c_stream_push(&c, slot_blob, 0u, 4u) == -(int64_t)(B8G_STATUS_USER + B8G_SI_ERR_READONLY));

  const char *msg = "hello b8g-si";
  size_t n = b8g_strlen(msg);
  b8g_memcpy(guest_mem, msg, n);
  assert(b8g_c_stream_push(&c, c.slot_stdout, 0u, (uint32_t)n) == (int64_t)n);
  assert(b8g_memcmp(stdout_stream.buf, msg, n) == 0);
  assert(b8g_c_time_ns(&c) == 1700000000000000000ULL);
  assert(b8g_c_entropy(&c, 0u, 16u) == B8G_STATUS_OK);
  assert(b8g_c_release(&c, 0u) == B8G_STATUS_OK);
  assert(lg.unloaded_count == 1u);
}

static void test_wasi_projection(void) {
  b8g_lattice_guard_t lg = {0};
  lg.effective.cap_mask = B8G_WASI_CAP_STDOUT | B8G_WASI_CAP_CLOCK_MONO |
                          B8G_WASI_CAP_RANDOM | B8G_WASI_CAP_FS_READ;
  b8g_guard_vtable_t vt = b8g_lattice_make_guard(&lg);

  b8g_kernel_t k;
  uint32_t task = 0u;
  assert(b8g_kernel_init(&k, &vt) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);

  uint8_t mem[64] = {0}, out_buf[64] = {0};
  b8g_si_stream_t s_out = b8g_si_stream_make(out_buf, sizeof(out_buf));
  b8g_wasi_t w;
  b8g_wasi_init(&w, &k, task, mem, sizeof(mem));

  /* Zero ambient authority before grant */
  assert(b8g_wasi_fd_write(&w, 1u, 0u, 4u).err == B8G_WASI_ENOTCAPABLE);
  assert(b8g_wasi_grant_stdout(&w, &s_out, 0x101u) == B8G_OK);
  assert(b8g_wasi_grant_clock(&w, fixed_clock, 0x104u) == B8G_OK);

  memcpy(mem, "hello wasi", 10u);
  b8g_wasi_io_result_t wr = b8g_wasi_fd_write(&w, 1u, 0u, 10u);
  assert(wr.err == B8G_WASI_ESUCCESS && wr.bytes == 10u);
  assert(memcmp(out_buf, "hello wasi", 10u) == 0);
  b8g_wasi_clock_result_t tm = b8g_wasi_clock_time_get(&w);
  assert(tm.err == B8G_WASI_ESUCCESS && tm.timestamp_ns == 1700000000000000000ULL);
}

int main(void) {
  test_lattice_and_kernel();
  test_b8g_si_verbs();
  test_wasi_projection();
  printf("[b8g-selftest] OK (kernel + lattice + b8g-si + wasi)\n");
  return 0;
}
