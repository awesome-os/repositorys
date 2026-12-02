/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-web-slab.c
 *
 * 5th `lo`-loadable B8G C11 module (`b8g-web-slab.dll` / `.so`) implementing
 * the multi-protocol Slab-SAB Router (`lo.router.*`) directly inside `B8G_ARENA_V1`.
 *
 * Compile with self-hosted b8g-cc.exe (-Werror):
 *   .\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
 *       -DB8G_SHARED -shared -Iinterface/kernel interface\kernel\b8g-web-slab.c \
 *       -o compiler\out\boot\b8g-web-slab.dll
 */
#include <stdint.h>
#include <string.h>
#include "b8g-lo-abi.h"
#include "b8g-web-slab.h"

static b8g_web_slab_t *g_slab = NULL;

static const b8g_lo_info_t kWebSlabInfo = {
  B8G_LO_ABI_MAGIC,
  B8G_LO_ABI_VER,
  B8G_PROTO_ALL,
  (uint32_t)sizeof(b8g_web_slab_t),
  "b8g-web-slab",
  "b8g/web/slab-router"
};

B8G_LO_EXPORT const b8g_lo_info_t *b8g_mod_info(void) {
  return &kWebSlabInfo;
}

B8G_LO_EXPORT int32_t b8g_mod_init(void *arena_ptr, uint64_t arena_bytes) {
  if (!arena_ptr || arena_bytes < (uint64_t)sizeof(b8g_web_slab_t) + 65536ull) return 0;
  /* Place Slab-SAB router at +64 KB inside shared B8G_ARENA_V1 (zero overlap with WASI scratch) */
  g_slab = (b8g_web_slab_t *)((uint8_t *)arena_ptr + 65536u);
  b8g_web_slab_init(g_slab);
  return 1;
}

B8G_LO_EXPORT int64_t b8g_mod_step(uint32_t op, uint64_t arg) {
  (void)arg;
  if (!g_slab) return -1;
  if (op == 1u) {
    /* Self-test: ONE multi-protocol route serving HTTP/1.1 + HTTP/2 + HTTP/3 + WSS + Pipe */
    b8g_web_slab_init(g_slab);
    b8g_web_slab_add_route(g_slab, B8G_PROTO_HTTP1 | B8G_PROTO_HTTP2 | B8G_PROTO_HTTP3,
                           B8G_METHOD_GET, "/static/*", 100u, 1u, 0u, 128u);
    b8g_web_slab_add_route(g_slab, B8G_PROTO_ALL,
                           B8G_METHOD_ANY, "/hil/:jobId/stream", 200u, 0u, 0u, 0u);

    int32_t r_static = b8g_web_slab_dispatch(g_slab, B8G_PROTO_HTTP2, B8G_METHOD_GET, "/static/app.wasm", 0u, 0u);
    int32_t r_wss    = b8g_web_slab_dispatch(g_slab, B8G_PROTO_WSS,   B8G_METHOD_GET, "/hil/ci-42/stream", 0u, 32u);
    int32_t r_h3     = b8g_web_slab_dispatch(g_slab, B8G_PROTO_HTTP3, B8G_METHOD_GET, "/hil/ci-42/stream", 32u, 32u);
    int32_t r_pipe   = b8g_web_slab_dispatch(g_slab, B8G_PROTO_PIPE,  B8G_METHOD_ANY, "/hil/ci-42/stream", 64u, 16u);
    int32_t r_miss   = b8g_web_slab_dispatch(g_slab, B8G_PROTO_WSS,   B8G_METHOD_GET, "/static/app.wasm", 0u, 0u);

    return (r_static == 100 && r_wss == 200 && r_h3 == 200 && r_pipe == 200 && r_miss == -1 &&
            g_slab->static_hits == 1u && g_slab->dynamic_hits == 3u) ? 1 : 0;
  }
  return 0;
}

B8G_LO_EXPORT void b8g_mod_close(void) {
  g_slab = NULL;
}
