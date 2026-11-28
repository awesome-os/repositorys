/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * wasi-host.c - Thin legacy WASI Preview 1 adapter over sysroot/b8g-si.c.
 *
 * Zero duplicated I/O, clock, entropy, or release logic: everything delegates
 * to B8G-SI. Only FD-table indexing and WASI errno mapping live here.
 */
#include "wasi-host.h"

void b8g_wasi_init(b8g_wasi_t *w, b8g_kernel_t *k, uint32_t task_id,
                   uint8_t *guest_mem, size_t guest_mem_len) {
  volatile uint8_t *p = (volatile uint8_t *)w;
  for (size_t i = 0u; i < sizeof(*w); ++i) p[i] = 0u;
  b8g_si_host_init(&w->si, k, task_id, guest_mem, guest_mem_len);
}

b8g_err_t b8g_wasi_grant_stdout(b8g_wasi_t *w, b8g_si_stream_t *stream, uint64_t lock) {
  return b8g_si_grant_stream(&w->si, stream, lock, B8G_WASI_CAP_STDOUT, &w->fd_slots[1]);
}

b8g_err_t b8g_wasi_grant_ro_blob(b8g_wasi_t *w, uint32_t fd, b8g_si_blob_t *blob, uint64_t lock) {
  if (fd >= B8G_WASI_MAX_FDS) return B8G_ERR_NO_FREE_SLOT;
  return b8g_si_grant_blob(&w->si, blob, lock, B8G_WASI_CAP_FS_READ, &w->fd_slots[fd]);
}

b8g_err_t b8g_wasi_grant_rw_stream(b8g_wasi_t *w, uint32_t fd, b8g_si_stream_t *stream, uint64_t lock) {
  if (fd >= B8G_WASI_MAX_FDS) return B8G_ERR_NO_FREE_SLOT;
  return b8g_si_grant_stream(&w->si, stream, lock,
                             B8G_WASI_CAP_FS_READ | B8G_WASI_CAP_FS_WRITE,
                             &w->fd_slots[fd]);
}

b8g_err_t b8g_wasi_grant_clock(b8g_wasi_t *w, b8g_si_clock_fn fn, uint64_t lock) {
  return b8g_si_grant_time(&w->si, fn, lock, B8G_WASI_CAP_CLOCK_MONO, &w->clock_slot);
}

b8g_err_t b8g_wasi_grant_random(b8g_wasi_t *w, uint64_t seed, uint64_t lock) {
  return b8g_si_grant_entropy(&w->si, seed, lock, B8G_WASI_CAP_RANDOM, &w->random_slot);
}

b8g_err_t b8g_wasi_grant_exit(b8g_wasi_t *w, uint64_t lock) {
  return b8g_si_grant_release(&w->si, lock, B8G_WASI_CAP_EXIT, &w->exit_slot);
}

b8g_wasi_io_result_t b8g_wasi_fd_write(b8g_wasi_t *w, uint32_t fd, uint32_t ptr, uint32_t len) {
  b8g_wasi_io_result_t out = { B8G_WASI_EBADF, 0u };
  if (fd >= B8G_WASI_MAX_FDS) return out;
  if (w->fd_slots[fd] == 0u) { out.err = B8G_WASI_ENOTCAPABLE; return out; }

  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = w->fd_slots[fd];
  req.opcode = B8G_WASI_OP_FD_WRITE;
  req.payload_off = ptr;
  req.payload_len = len;
  if (!b8g_si_dispatch_one(&w->si, &req, &res)) { out.err = B8G_WASI_ENOTCAPABLE; return out; }
  out.err = b8g_wasi_status_to_errno(res.status);
  out.bytes = (uint32_t)res.tag[0];
  return out;
}

b8g_wasi_io_result_t b8g_wasi_fd_read(b8g_wasi_t *w, uint32_t fd, uint32_t ptr, uint32_t len) {
  b8g_wasi_io_result_t out = { B8G_WASI_EBADF, 0u };
  if (fd >= B8G_WASI_MAX_FDS) return out;
  if (w->fd_slots[fd] == 0u) { out.err = B8G_WASI_ENOTCAPABLE; return out; }

  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = w->fd_slots[fd];
  req.opcode = B8G_WASI_OP_FD_READ;
  req.payload_off = ptr;
  req.payload_len = len;
  if (!b8g_si_dispatch_one(&w->si, &req, &res)) { out.err = B8G_WASI_ENOTCAPABLE; return out; }
  out.err = b8g_wasi_status_to_errno(res.status);
  out.bytes = (uint32_t)res.tag[0];
  return out;
}

b8g_wasi_clock_result_t b8g_wasi_clock_time_get(b8g_wasi_t *w) {
  b8g_wasi_clock_result_t out = { B8G_WASI_ENOTCAPABLE, 0u };
  if (w->clock_slot == 0u) return out;
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = w->clock_slot;
  req.opcode = B8G_WASI_OP_CLOCK_TIME_GET;
  if (!b8g_si_dispatch_one(&w->si, &req, &res)) return out;
  out.err = b8g_wasi_status_to_errno(res.status);
  out.timestamp_ns = res.tag[0];
  return out;
}

uint16_t b8g_wasi_random_get(b8g_wasi_t *w, uint32_t ptr, uint32_t len) {
  if (w->random_slot == 0u) return B8G_WASI_ENOTCAPABLE;
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = w->random_slot;
  req.opcode = B8G_WASI_OP_RANDOM_GET;
  req.payload_off = ptr;
  req.payload_len = len;
  if (!b8g_si_dispatch_one(&w->si, &req, &res)) return B8G_WASI_ENOTCAPABLE;
  return b8g_wasi_status_to_errno(res.status);
}

uint16_t b8g_wasi_proc_exit(b8g_wasi_t *w, uint32_t code) {
  if (w->exit_slot == 0u) return B8G_WASI_ENOTCAPABLE;
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = w->exit_slot;
  req.opcode = B8G_WASI_OP_PROC_EXIT;
  req.tag[0] = code;
  if (!b8g_si_dispatch_one(&w->si, &req, &res)) return B8G_WASI_ENOTCAPABLE;
  return b8g_wasi_status_to_errno(res.status);
}

b8g_err_t b8g_wasi_kick_ring(b8g_wasi_t *w, b8g_task_arena_t *ext_arena,
                             const b8g_ring_entry_t *sq, b8g_ring_entry_t *cq,
                             uint32_t ring_cap, uint32_t max_ops, uint32_t *out_done) {
  return b8g_si_kick_ring(&w->si, ext_arena, sq, cq, ring_cap, max_ops, out_done);
}
