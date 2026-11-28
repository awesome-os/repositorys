/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-c.h - The single Awesome-OS C11 sysroot (`b8g-c`) over B8G-SI.
 *
 * Freestanding, zero host-OS headers, zero POSIX. Guest programs call the 5
 * orthogonal B8G-SI verbs (`CAS_READ`, `STREAM_PUSH`/`PULL`, `TIME_NOW`,
 * `ENTROPY`, `RELEASE`) over Mode B batched rings (`b8g-si.h`).
 */
#ifndef B8G_SYSROOT_C_H
#define B8G_SYSROOT_C_H

#include "b8g-si.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t (*b8g_c_kick_fn)(void *kick_ctx, uint32_t max_ops);

/* Guest-side Mode B ring context + pinned capability slots. */
typedef struct b8g_c_ctx {
  b8g_task_arena_t *arena;
  b8g_ring_entry_t *sq;
  b8g_ring_entry_t *cq;
  uint32_t ring_mask; /* capacity - 1 (power of two) */
  b8g_c_kick_fn kick;
  void *kick_ctx;

  /* Pinned B8G-SI capability handles (0 = not granted). */
  uint32_t slot_stdout;
  uint32_t slot_time;
  uint32_t slot_entropy;
  uint32_t slot_release;
} b8g_c_ctx_t;

/* Freestanding memory & string primitives (zero libc dependency). */
static inline void *b8g_memcpy(void *dst, const void *src, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  const uint8_t *s = (const uint8_t *)src;
  for (size_t i = 0u; i < n; ++i) d[i] = s[i];
  return dst;
}

static inline void *b8g_memset(void *dst, int val, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  for (size_t i = 0u; i < n; ++i) d[i] = (uint8_t)val;
  return dst;
}

static inline int b8g_memcmp(const void *a, const void *b, size_t n) {
  const uint8_t *pa = (const uint8_t *)a;
  const uint8_t *pb = (const uint8_t *)b;
  for (size_t i = 0u; i < n; ++i) {
    if (pa[i] != pb[i]) return (int)pa[i] - (int)pb[i];
  }
  return 0;
}

static inline size_t b8g_strlen(const char *s) {
  size_t n = 0u;
  while (s[n] != '\0') ++n;
  return n;
}

/* Single-op Mode B round-trip (batch callers push multiple entries then kick once). */
static inline uint32_t b8g_c_call(b8g_c_ctx_t *c, const b8g_ring_entry_t *req,
                                  b8g_ring_entry_t *out) {
  if (c == NULL || c->kick == NULL || req == NULL || out == NULL) {
    return B8G_STATUS_NO_CAP;
  }
  if (!b8g_ring_sq_push(c->arena, c->sq, c->ring_mask, req)) {
    return B8G_STATUS_DENIED;
  }
  c->kick(c->kick_ctx, 1u);
  if (!b8g_ring_cq_pop(c->arena, c->cq, c->ring_mask, out)) {
    return B8G_STATUS_DENIED;
  }
  return out->status;
}

/* The 5 native B8G-SI guest calls. */
static inline int64_t b8g_c_cas_read(b8g_c_ctx_t *c, uint32_t blob_slot,
                                     uint32_t buf_off, uint32_t len) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = blob_slot;
  req.opcode = B8G_SI_OP_CAS_READ;
  req.payload_off = buf_off;
  req.payload_len = len;
  uint32_t st = b8g_c_call(c, &req, &res);
  return (st == B8G_STATUS_OK) ? (int64_t)res.tag[0] : -(int64_t)st;
}

static inline int64_t b8g_c_stream_push(b8g_c_ctx_t *c, uint32_t stream_slot,
                                        uint32_t buf_off, uint32_t len) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = stream_slot;
  req.opcode = B8G_SI_OP_STREAM_PUSH;
  req.payload_off = buf_off;
  req.payload_len = len;
  uint32_t st = b8g_c_call(c, &req, &res);
  return (st == B8G_STATUS_OK) ? (int64_t)res.tag[0] : -(int64_t)st;
}

static inline int64_t b8g_c_stream_pull(b8g_c_ctx_t *c, uint32_t stream_slot,
                                        uint32_t buf_off, uint32_t len) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = stream_slot;
  req.opcode = B8G_SI_OP_STREAM_PULL;
  req.payload_off = buf_off;
  req.payload_len = len;
  uint32_t st = b8g_c_call(c, &req, &res);
  return (st == B8G_STATUS_OK) ? (int64_t)res.tag[0] : -(int64_t)st;
}

static inline uint64_t b8g_c_time_ns(b8g_c_ctx_t *c) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = c->slot_time;
  req.opcode = B8G_SI_OP_TIME_NOW;
  return (b8g_c_call(c, &req, &res) == B8G_STATUS_OK) ? res.tag[0] : 0u;
}

static inline uint32_t b8g_c_entropy(b8g_c_ctx_t *c, uint32_t buf_off, uint32_t len) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = c->slot_entropy;
  req.opcode = B8G_SI_OP_ENTROPY;
  req.payload_off = buf_off;
  req.payload_len = len;
  return b8g_c_call(c, &req, &res);
}

static inline uint32_t b8g_c_release(b8g_c_ctx_t *c, uint32_t code) {
  b8g_ring_entry_t req = {0}, res = {0};
  req.cap_handle = c->slot_release;
  req.opcode = B8G_SI_OP_RELEASE;
  req.tag[0] = code;
  return b8g_c_call(c, &req, &res);
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_C_H */
