/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-web-slab.h
 *
 * Zero-Boundary Multi-Protocol Slab-SAB Router (`lo.router.*`) in Freestanding C11.
 *
 * One route table matches across ALL protocols via a protocol bitmask
 * (HTTP/1.1, HTTP/2, HTTP/3, WSS, B8G-Pipe) — eliminating HTTP upgrade/downgrade
 * and WebSocket route-duplication bugs. Static/CAS routes resolve 100% in C land
 * (0 V8 boundary crossings); dynamic routes push a compact SQ entry into B8G_ARENA_V1.
 */
#pragma once
#include <stdint.h>
#include <string.h>

#define B8G_PROTO_HTTP1  (1u << 0)
#define B8G_PROTO_HTTP2  (1u << 1)
#define B8G_PROTO_HTTP3  (1u << 2)
#define B8G_PROTO_WSS    (1u << 3)
#define B8G_PROTO_PIPE   (1u << 4)
#define B8G_PROTO_ALL    0x1Fu

#define B8G_METHOD_ANY   0u
#define B8G_METHOD_GET   1u
#define B8G_METHOD_POST  2u
#define B8G_METHOD_PUT   3u
#define B8G_METHOD_DEL   4u

#define B8G_SLAB_MAX_ROUTES 128u
#define B8G_SLAB_SQ_CAP     64u

typedef struct {
  uint32_t proto_mask;
  uint16_t method;
  uint16_t flags;       /* bit 0: static C-land blob (0 JS crossing) */
  uint32_t handler_id;
  uint32_t static_off;  /* offset in B8G_ARENA_V1 if static */
  uint32_t static_len;
  char pattern[96];
} b8g_route_slot_t;

typedef struct {
  uint32_t proto;
  uint32_t handler_id;
  uint32_t req_off;
  uint32_t req_len;
} b8g_slab_sq_entry_t;

typedef struct {
  uint32_t route_count;
  uint32_t sq_head;
  uint32_t sq_tail;
  uint32_t static_hits;
  uint32_t dynamic_hits;
  b8g_route_slot_t routes[B8G_SLAB_MAX_ROUTES];
  b8g_slab_sq_entry_t sq[B8G_SLAB_SQ_CAP];
} b8g_web_slab_t;

static inline void b8g_web_slab_init(b8g_web_slab_t *s) {
  memset(s, 0, sizeof(*s));
}

static inline int b8g_web_slab_add_route(b8g_web_slab_t *s, uint32_t proto_mask,
                                         uint16_t method, const char *pattern,
                                         uint32_t handler_id, uint16_t flags,
                                         uint32_t static_off, uint32_t static_len) {
  if (!s || !pattern || s->route_count >= B8G_SLAB_MAX_ROUTES) return 0;
  b8g_route_slot_t *r = &s->routes[s->route_count++];
  memset(r, 0, sizeof(*r));
  r->proto_mask = proto_mask;
  r->method = method;
  r->flags = flags;
  r->handler_id = handler_id;
  r->static_off = static_off;
  r->static_len = static_len;
  size_t len = strlen(pattern);
  if (len >= sizeof(r->pattern)) len = sizeof(r->pattern) - 1u;
  memcpy(r->pattern, pattern, len);
  r->pattern[len] = '\0';
  return 1;
}

/* Zero-allocation Hono-style segment matcher supporting `:param` and `*` wildcards */
static inline int b8g_route_match_path(const char *pat, const char *path) {
  while (*pat && *path) {
    if (*pat == '*') return 1;
    if (*pat == ':') {
      while (*pat && *pat != '/') ++pat;
      while (*path && *path != '/') ++path;
      continue;
    }
    if (*pat != *path) return 0;
    ++pat;
    ++path;
  }
  if (*pat == '*') return 1;
  return (*pat == '\0' && *path == '\0') ? 1 : 0;
}

static inline int32_t b8g_web_slab_dispatch(b8g_web_slab_t *s, uint32_t proto,
                                            uint16_t method, const char *path,
                                            uint32_t req_off, uint32_t req_len) {
  if (!s || !path) return -1;
  for (uint32_t i = 0; i < s->route_count; ++i) {
    const b8g_route_slot_t *r = &s->routes[i];
    if ((r->proto_mask & proto) == 0u) continue;
    if (r->method != B8G_METHOD_ANY && r->method != method) continue;
    if (!b8g_route_match_path(r->pattern, path)) continue;

    if ((r->flags & 1u) != 0u) {
      s->static_hits++;
      return (int32_t)r->handler_id; /* Served 100% in C land — 0 JS crossing */
    }
    uint32_t slot = s->sq_tail & (B8G_SLAB_SQ_CAP - 1u);
    s->sq[slot].proto = proto;
    s->sq[slot].handler_id = r->handler_id;
    s->sq[slot].req_off = req_off;
    s->sq[slot].req_len = req_len;
    s->sq_tail++;
    s->dynamic_hits++;
    return (int32_t)r->handler_id;
  }
  return -1;
}
