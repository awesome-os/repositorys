/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-si.c - Freestanding C11 implementation of the 5 native B8G-SI verbs.
 *
 * Depends ONLY on `kernel/b8g-kernel.h` and `sysroot/include/b8g-si.h`.
 * Zero POSIX, zero WASI, zero libc/stdlib.
 */
#include "b8g-kernel.h"
#include "b8g-si.h"

static void si_copy(uint8_t *dst, const uint8_t *src, size_t n) {
  for (size_t i = 0u; i < n; ++i) dst[i] = src[i];
}

static bool si_in_bounds(const b8g_si_host_t *h, uint64_t ptr, uint64_t len) {
  return (ptr + len) >= ptr && (ptr + len) <= (uint64_t)h->mem_len;
}

static uint32_t blob_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)arena;
  b8g_si_blob_ctx_t *bc = (b8g_si_blob_ctx_t *)ctx;
  if (e->opcode == B8G_SI_OP_STREAM_PUSH) {
    return B8G_STATUS_USER + B8G_SI_ERR_READONLY;
  }
  if (e->opcode != B8G_SI_OP_CAS_READ && e->opcode != B8G_SI_OP_STREAM_PULL) {
    return B8G_STATUS_USER + B8G_SI_ERR_ENOSYS;
  }
  if (!si_in_bounds(bc->host, e->payload_off, e->payload_len)) {
    return B8G_STATUS_USER + B8G_SI_ERR_EFAULT;
  }
  size_t off = (size_t)e->payload_off;
  size_t len = (size_t)e->payload_len;
  size_t rem = bc->blob->len - bc->blob->read_pos;
  size_t n = (len < rem) ? len : rem;
  si_copy(bc->host->mem + off, bc->blob->data + bc->blob->read_pos, n);
  bc->blob->read_pos += n;
  e->tag[0] = (uint64_t)n;
  return B8G_STATUS_OK;
}

static uint32_t stream_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)arena;
  b8g_si_stream_ctx_t *sc = (b8g_si_stream_ctx_t *)ctx;
  if (!si_in_bounds(sc->host, e->payload_off, e->payload_len)) {
    return B8G_STATUS_USER + B8G_SI_ERR_EFAULT;
  }
  size_t off = (size_t)e->payload_off;
  size_t len = (size_t)e->payload_len;

  if (e->opcode == B8G_SI_OP_STREAM_PUSH) {
    size_t avail = sc->stream->cap - sc->stream->len;
    size_t n = (len < avail) ? len : avail;
    si_copy(sc->stream->buf + sc->stream->len, sc->host->mem + off, n);
    sc->stream->len += n;
    e->tag[0] = (uint64_t)n;
    return B8G_STATUS_OK;
  }
  if (e->opcode == B8G_SI_OP_STREAM_PULL || e->opcode == B8G_SI_OP_CAS_READ) {
    size_t rem = sc->stream->len - sc->stream->read_pos;
    size_t n = (len < rem) ? len : rem;
    si_copy(sc->host->mem + off, sc->stream->buf + sc->stream->read_pos, n);
    sc->stream->read_pos += n;
    e->tag[0] = (uint64_t)n;
    return B8G_STATUS_OK;
  }
  return B8G_STATUS_USER + B8G_SI_ERR_ENOSYS;
}

static uint32_t time_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)arena;
  if (e->opcode != B8G_SI_OP_TIME_NOW) return B8G_STATUS_USER + B8G_SI_ERR_ENOSYS;
  b8g_si_host_t *h = (b8g_si_host_t *)ctx;
  e->tag[0] = h->clock_fn();
  return B8G_STATUS_OK;
}

static uint32_t entropy_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)arena;
  if (e->opcode != B8G_SI_OP_ENTROPY) return B8G_STATUS_USER + B8G_SI_ERR_ENOSYS;
  b8g_si_entropy_ctx_t *ec = (b8g_si_entropy_ctx_t *)ctx;
  if (!si_in_bounds(ec->host, e->payload_off, e->payload_len)) {
    return B8G_STATUS_USER + B8G_SI_ERR_EFAULT;
  }
  size_t off = (size_t)e->payload_off;
  size_t len = (size_t)e->payload_len;
  for (size_t i = 0u; i < len; ++i) {
    uint64_t x = ec->state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    ec->state = x;
    ec->host->mem[off + i] = (uint8_t)((x * 0x2545F4914F6CDD1DULL) >> 56);
  }
  return B8G_STATUS_OK;
}

static uint32_t release_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)arena;
  if (e->opcode != B8G_SI_OP_RELEASE) return B8G_STATUS_USER + B8G_SI_ERR_ENOSYS;
  b8g_si_host_t *h = (b8g_si_host_t *)ctx;
  h->released = true;
  h->release_code = (uint32_t)e->tag[0];
  return B8G_STATUS_OK;
}

void b8g_si_host_init(b8g_si_host_t *h, b8g_kernel_t *k, uint32_t task_id,
                      uint8_t *guest_mem, size_t guest_mem_len) {
  volatile uint8_t *p = (volatile uint8_t *)h;
  for (size_t i = 0u; i < sizeof(*h); ++i) p[i] = 0u;
  h->k = k;
  h->task_id = task_id;
  h->mem = guest_mem;
  h->mem_len = guest_mem_len;
}

b8g_err_t b8g_si_grant_blob(b8g_si_host_t *h, b8g_si_blob_t *blob,
                            uint64_t lock, uint64_t mask, uint32_t *out_slot) {
  if (h->blob_count >= B8G_SI_MAX_BINDINGS) return B8G_ERR_NO_FREE_SLOT;
  b8g_si_blob_ctx_t *bc = &h->blob_ctxs[h->blob_count++];
  bc->host = h;
  bc->blob = blob;
  return b8g_kernel_grant(h->k, h->task_id, blob_handler, bc, lock, mask, out_slot);
}

b8g_err_t b8g_si_grant_stream(b8g_si_host_t *h, b8g_si_stream_t *stream,
                              uint64_t lock, uint64_t mask, uint32_t *out_slot) {
  if (h->stream_count >= B8G_SI_MAX_BINDINGS) return B8G_ERR_NO_FREE_SLOT;
  b8g_si_stream_ctx_t *sc = &h->stream_ctxs[h->stream_count++];
  sc->host = h;
  sc->stream = stream;
  return b8g_kernel_grant(h->k, h->task_id, stream_handler, sc, lock, mask, out_slot);
}

b8g_err_t b8g_si_grant_time(b8g_si_host_t *h, b8g_si_clock_fn fn,
                            uint64_t lock, uint64_t mask, uint32_t *out_slot) {
  h->clock_fn = fn;
  return b8g_kernel_grant(h->k, h->task_id, time_handler, h, lock, mask, out_slot);
}

b8g_err_t b8g_si_grant_entropy(b8g_si_host_t *h, uint64_t seed,
                               uint64_t lock, uint64_t mask, uint32_t *out_slot) {
  h->entropy_ctx.host = h;
  h->entropy_ctx.state = (seed == 0u) ? 0x9E3779B97F4A7C15ULL : seed;
  return b8g_kernel_grant(h->k, h->task_id, entropy_handler, &h->entropy_ctx,
                          lock, mask, out_slot);
}

b8g_err_t b8g_si_grant_release(b8g_si_host_t *h, uint64_t lock, uint64_t mask,
                               uint32_t *out_slot) {
  return b8g_kernel_grant(h->k, h->task_id, release_handler, h, lock, mask, out_slot);
}

b8g_err_t b8g_si_kick_ring(b8g_si_host_t *h, b8g_task_arena_t *ext_arena,
                           const b8g_ring_entry_t *sq, b8g_ring_entry_t *cq,
                           uint32_t ring_cap, uint32_t max_ops, uint32_t *out_done) {
  b8g_err_t err = b8g_kernel_kick_ring(h->k, h->task_id, ext_arena, sq, cq,
                                       ring_cap, max_ops, out_done);
  if (err == B8G_OK && h->released) {
    (void)b8g_kernel_release(h->k, h->task_id);
  }
  return err;
}

bool b8g_si_dispatch_one(b8g_si_host_t *h, const b8g_ring_entry_t *req,
                         b8g_ring_entry_t *out) {
  if (b8g_kernel_submit(h->k, h->task_id, req) != B8G_OK) return false;
  b8g_kernel_run(h->k, 1u);
  if (!b8g_kernel_pop_completion(h->k, h->task_id, out)) return false;
  if (h->released) {
    (void)b8g_kernel_release(h->k, h->task_id);
  }
  return true;
}
