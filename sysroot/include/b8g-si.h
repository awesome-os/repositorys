/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-si.h - B8G System Interface (B8G-SI): 5 orthogonal post-POSIX verbs.
 *
 * Replaces POSIX's 45 synchronous FD/path syscalls with 5 capability-gated
 * Mode B ring verbs over `kernel/b8g-abi.h`:
 *   1. CAS_READ               - read immutable content-addressed blob into arena
 *   2. STREAM_PUSH / PULL     - zero-copy arena slice transfer (stdio, IPC, net)
 *   3. TIME_NOW               - monotonic clock / deadline scheduling
 *   4. ENTROPY                - fill arena slice with random bytes
 *   5. RELEASE                - consumer release -> zero-zombie unload
 *
 * Legacy standards (WASI, POSIX/musl, Node) map cleanly ON TOP of B8G-SI.
 */
#ifndef B8G_SYSROOT_SI_H
#define B8G_SYSROOT_SI_H

#include "b8g-abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 5 orthogonal B8G-SI capability mask bits (checked by b8g_guard_vtable_t.gate). */
#define B8G_SI_CAP_CAS_READ     (1ULL << 0)
#define B8G_SI_CAP_STREAM_PUSH  (1ULL << 1)
#define B8G_SI_CAP_STREAM_PULL  (1ULL << 2)
#define B8G_SI_CAP_TIME         (1ULL << 3)
#define B8G_SI_CAP_ENTROPY      (1ULL << 4)
#define B8G_SI_CAP_RELEASE      (1ULL << 5)

/* Ring opcodes (`b8g_ring_entry_t.opcode`). */
#define B8G_SI_OP_CAS_READ      1u
#define B8G_SI_OP_STREAM_PUSH   2u
#define B8G_SI_OP_STREAM_PULL   3u
#define B8G_SI_OP_TIME_NOW      4u
#define B8G_SI_OP_ENTROPY       5u
#define B8G_SI_OP_RELEASE       6u

/* B8G-SI handler error codes (returned as `B8G_STATUS_USER + code`). */
#define B8G_SI_ERR_EFAULT       1u /* arena slice out of bounds */
#define B8G_SI_ERR_READONLY     2u /* write attempted on immutable blob/stream */
#define B8G_SI_ERR_ENOSYS       3u /* unsupported verb for this capability */

/* Immutable content-addressed blob view (replaces read-only POSIX files). */
typedef struct b8g_si_blob {
  const uint8_t *data;
  size_t len;
  size_t read_pos; /* optional sequential cursor for streaming adapters */
} b8g_si_blob_t;

/* Mutable byte stream (replaces stdout, stderr, pipes, sockets, rw buffers). */
typedef struct b8g_si_stream {
  uint8_t *buf;
  size_t cap;
  size_t len;
  size_t read_pos;
} b8g_si_stream_t;

typedef uint64_t (*b8g_si_clock_fn)(void);

static inline b8g_si_blob_t b8g_si_blob_make(const uint8_t *data, size_t len) {
  b8g_si_blob_t b = { data, len, 0u };
  return b;
}

static inline b8g_si_stream_t b8g_si_stream_make(uint8_t *backing, size_t cap) {
  b8g_si_stream_t s = { backing, cap, 0u, 0u };
  return s;
}

/* Host-side B8G-SI runtime binding (requires b8g-kernel.h when hosting). */
#ifdef B8G_KERNEL_H

#define B8G_SI_MAX_BINDINGS 12u

typedef struct b8g_si_host b8g_si_host_t;

typedef struct b8g_si_blob_ctx {
  b8g_si_host_t *host;
  b8g_si_blob_t *blob;
} b8g_si_blob_ctx_t;

typedef struct b8g_si_stream_ctx {
  b8g_si_host_t *host;
  b8g_si_stream_t *stream;
} b8g_si_stream_ctx_t;

typedef struct b8g_si_entropy_ctx {
  b8g_si_host_t *host;
  uint64_t state;
} b8g_si_entropy_ctx_t;

struct b8g_si_host {
  b8g_kernel_t *k;
  uint32_t task_id;
  uint8_t *mem;
  size_t mem_len;

  b8g_si_blob_ctx_t blob_ctxs[B8G_SI_MAX_BINDINGS];
  uint32_t blob_count;
  b8g_si_stream_ctx_t stream_ctxs[B8G_SI_MAX_BINDINGS];
  uint32_t stream_count;

  b8g_si_clock_fn clock_fn;
  b8g_si_entropy_ctx_t entropy_ctx;

  bool released;
  uint32_t release_code;
};

void b8g_si_host_init(b8g_si_host_t *h, b8g_kernel_t *k, uint32_t task_id,
                      uint8_t *guest_mem, size_t guest_mem_len);

b8g_err_t b8g_si_grant_blob(b8g_si_host_t *h, b8g_si_blob_t *blob,
                            uint64_t lock, uint64_t mask, uint32_t *out_slot);

b8g_err_t b8g_si_grant_stream(b8g_si_host_t *h, b8g_si_stream_t *stream,
                              uint64_t lock, uint64_t mask, uint32_t *out_slot);

b8g_err_t b8g_si_grant_time(b8g_si_host_t *h, b8g_si_clock_fn fn,
                            uint64_t lock, uint64_t mask, uint32_t *out_slot);

b8g_err_t b8g_si_grant_entropy(b8g_si_host_t *h, uint64_t seed,
                               uint64_t lock, uint64_t mask, uint32_t *out_slot);

b8g_err_t b8g_si_grant_release(b8g_si_host_t *h, uint64_t lock, uint64_t mask,
                               uint32_t *out_slot);

/* Mode B zero-copy batched ring kick; auto-releases task if RELEASE ran. */
b8g_err_t b8g_si_kick_ring(b8g_si_host_t *h, b8g_task_arena_t *ext_arena,
                           const b8g_ring_entry_t *sq, b8g_ring_entry_t *cq,
                           uint32_t ring_cap, uint32_t max_ops, uint32_t *out_done);

/* Single-op dispatch helper for legacy adapters (WASI, POSIX). */
bool b8g_si_dispatch_one(b8g_si_host_t *h, const b8g_ring_entry_t *req,
                         b8g_ring_entry_t *out);

#endif /* B8G_KERNEL_H */

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_SI_H */
