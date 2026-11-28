/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * wasi-host.h - Thin legacy WASI Preview 1 adapter over sysroot B8G-SI.
 *
 * Holds only POSIX-WASI state (integer FD table + errno translation); all
 * actual I/O, clock, entropy, and zero-zombie release handlers live once in
 * `sysroot/b8g-si.c`.
 */
#ifndef B8G_INTERFACE_WASI_HOST_H
#define B8G_INTERFACE_WASI_HOST_H

#include "b8g-kernel.h"
#include "wasi-caps.h"

#ifdef __cplusplus
extern "C" {
#endif

#define B8G_WASI_MAX_FDS 8u

typedef struct b8g_wasi_io_result {
  uint16_t err;
  uint32_t bytes;
} b8g_wasi_io_result_t;

typedef struct b8g_wasi_clock_result {
  uint16_t err;
  uint64_t timestamp_ns;
} b8g_wasi_clock_result_t;

typedef struct b8g_wasi {
  b8g_si_host_t si;
  uint32_t fd_slots[B8G_WASI_MAX_FDS];
  uint32_t clock_slot;
  uint32_t random_slot;
  uint32_t exit_slot;
} b8g_wasi_t;

void b8g_wasi_init(b8g_wasi_t *w, b8g_kernel_t *k, uint32_t task_id,
                   uint8_t *guest_mem, size_t guest_mem_len);

/* Fine-grained WASI grants (mapped directly onto B8G-SI grants). */
b8g_err_t b8g_wasi_grant_stdout(b8g_wasi_t *w, b8g_si_stream_t *stream, uint64_t lock);
b8g_err_t b8g_wasi_grant_ro_blob(b8g_wasi_t *w, uint32_t fd, b8g_si_blob_t *blob, uint64_t lock);
b8g_err_t b8g_wasi_grant_rw_stream(b8g_wasi_t *w, uint32_t fd, b8g_si_stream_t *stream, uint64_t lock);
b8g_err_t b8g_wasi_grant_clock(b8g_wasi_t *w, b8g_si_clock_fn fn, uint64_t lock);
b8g_err_t b8g_wasi_grant_random(b8g_wasi_t *w, uint64_t seed, uint64_t lock);
b8g_err_t b8g_wasi_grant_exit(b8g_wasi_t *w, uint64_t lock);

/* Mode A (Legacy Bridge): per-call wasi_snapshot_preview1 shims over B8G-SI. */
b8g_wasi_io_result_t b8g_wasi_fd_write(b8g_wasi_t *w, uint32_t fd, uint32_t ptr, uint32_t len);
b8g_wasi_io_result_t b8g_wasi_fd_read(b8g_wasi_t *w, uint32_t fd, uint32_t ptr, uint32_t len);
b8g_wasi_clock_result_t b8g_wasi_clock_time_get(b8g_wasi_t *w);
uint16_t b8g_wasi_random_get(b8g_wasi_t *w, uint32_t ptr, uint32_t len);
uint16_t b8g_wasi_proc_exit(b8g_wasi_t *w, uint32_t code);

/* Mode B passthrough directly to B8G-SI batched ring kick. */
b8g_err_t b8g_wasi_kick_ring(b8g_wasi_t *w, b8g_task_arena_t *ext_arena,
                             const b8g_ring_entry_t *sq, b8g_ring_entry_t *cq,
                             uint32_t ring_cap, uint32_t max_ops, uint32_t *out_done);

#ifdef __cplusplus
}
#endif

#endif /* B8G_INTERFACE_WASI_HOST_H */
