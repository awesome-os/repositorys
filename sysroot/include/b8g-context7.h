/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-context7.h - Compact 32-byte C11 7-Tuple Execution Context Algebra.
 *
 * Implements C_cloud = (B, D, L, T, kappa, Lambda, Omega):
 *   B      : ExecutionBoundary  (host-win32, host-posix, wasi, baremetal, remote)
 *   D      : DisplayContext     (headless < background < interactive < sectium-art)
 *   L      : LifetimePolicy     (oneshot, ephemeral, warm-ram, daemon)
 *   T      : IpcTransport       (b8g-arena, os-pipe, af-vsock, cdp-pipe; no HTTP!)
 *   kappa  : CapabilityContext  (cap_mask, epoch, tenant_id, private_data)
 *   Lambda : LocalityZone       (local-ram < lan < region < public-edge)
 *   Omega  : PersonaPlane       (consumer < creator < devops < kernel-audit)
 *
 * Plugs directly into `b8g_guard_vtable_t` BEFORE `b8g_kernel_materialize()`
 * and on every ring dispatch — keeping `kernel/b8g-kernel.c` untouched and tiny.
 *
 * Pure freestanding C11/C++11, zero dependencies beyond `b8g-abi.h`.
 */
#ifndef B8G_SYSROOT_CONTEXT7_H
#define B8G_SYSROOT_CONTEXT7_H

#include "b8g-abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* B: ExecutionBoundary */
#define B8G_BOUNDARY_HOST_WIN32  0u
#define B8G_BOUNDARY_HOST_POSIX  1u
#define B8G_BOUNDARY_WASI        2u
#define B8G_BOUNDARY_BAREMETAL   3u
#define B8G_BOUNDARY_REMOTE      4u

/* D: DisplayContext (ordered by visual reachability rank) */
#define B8G_DISPLAY_HEADLESS     0u
#define B8G_DISPLAY_BACKGROUND   1u
#define B8G_DISPLAY_INTERACTIVE  2u
#define B8G_DISPLAY_SECTIUM_ART  3u

/* L: LifetimePolicy */
#define B8G_LIFETIME_ONESHOT     0u
#define B8G_LIFETIME_EPHEMERAL   1u
#define B8G_LIFETIME_WARM_RAM    2u
#define B8G_LIFETIME_DAEMON      3u

/* T: IpcTransport (B8G016 forbids local HTTP IPC) */
#define B8G_TRANSPORT_ARENA      0u
#define B8G_TRANSPORT_OS_PIPE    1u
#define B8G_TRANSPORT_AF_VSOCK   2u
#define B8G_TRANSPORT_CDP_PIPE   3u
#define B8G_TRANSPORT_HTTP_LOCAL 0xFFu /* forbidden by B8G016 */

/* Lambda: LocalityZone (ordered from strictest sovereignty to widest) */
#define B8G_LOCALITY_LOCAL_RAM   0u
#define B8G_LOCALITY_LAN         1u
#define B8G_LOCALITY_REGION      2u
#define B8G_LOCALITY_PUBLIC_EDGE 3u

/* Omega: PersonaPlane (consumer = 0 => zero .tee() / zero telemetry overhead) */
#define B8G_PERSONA_CONSUMER     0u
#define B8G_PERSONA_CREATOR      1u
#define B8G_PERSONA_DEVOPS       2u
#define B8G_PERSONA_KERNEL_AUDIT 3u

/* Context flags */
#define B8G_CTX_FLAG_PRIVATE_DATA (1u << 0)

/* Admissibility violation bitmask (0 = admissible) */
#define B8G_CTX_OK                    0u
#define B8G_CTX_ERR_DISPLAY           (1u << 0) /* D: caller cannot render req display */
#define B8G_CTX_ERR_HTTP_IPC          (1u << 1) /* T: B8G016 local HTTP IPC forbidden  */
#define B8G_CTX_ERR_CAPABILITY        (1u << 2) /* kappa: caller lacks required caps   */
#define B8G_CTX_ERR_EPOCH_STALE       (1u << 3) /* kappa: caller epoch < required      */
#define B8G_CTX_ERR_LOCALITY          (1u << 4) /* Lambda: private data leaves zone    */
#define B8G_CTX_ERR_PERSONA           (1u << 5) /* Omega: persona privilege escalation */
#define B8G_CTX_ERR_TENANT            (1u << 6) /* kappa: cross-tenant isolation break */

typedef struct b8g_context7 {
  uint8_t boundary;  /* B */
  uint8_t display;   /* D */
  uint8_t lifetime;  /* L */
  uint8_t transport; /* T */
  uint8_t locality;  /* Lambda */
  uint8_t persona;   /* Omega */
  uint8_t flags;     /* B8G_CTX_FLAG_* */
  uint8_t reserved;
  uint64_t cap_mask;  /* kappa: granted/required capability bitmask */
  uint64_t epoch;     /* kappa: monotonic epoch fence               */
  uint64_t tenant_id; /* kappa: 0 = wildcard/system, else tenant id */
} b8g_context7_t;

B8G_STATIC_ASSERT(sizeof(b8g_context7_t) == 32u, "b8g_context7_t must be 32 bytes");

/* Checks all 6 admissibility invariants before b8g_kernel_materialize().
 * Returns B8G_CTX_OK (0) iff admissible; otherwise bitmask of violations. */
static inline uint32_t b8g_context7_check_admissibility(
    const b8g_context7_t *caller, const b8g_context7_t *req) {
  uint32_t v = B8G_CTX_OK;
  if (caller == NULL || req == NULL) return B8G_CTX_ERR_CAPABILITY;

  /* 1. Visual Reachability (D): caller display rank must cover req display */
  if (caller->display < req->display) v |= B8G_CTX_ERR_DISPLAY;

  /* 2. Local IPC Purity (T / B8G016): forbid 127.0.0.1 HTTP IPC */
  if (caller->transport == B8G_TRANSPORT_HTTP_LOCAL ||
      req->transport == B8G_TRANSPORT_HTTP_LOCAL) {
    v |= B8G_CTX_ERR_HTTP_IPC;
  }

  /* 3. Capability Inclusion & Epoch Fence (kappa) */
  if (((caller->cap_mask & req->cap_mask) ^ req->cap_mask) != 0u) {
    v |= B8G_CTX_ERR_CAPABILITY;
  }
  if (caller->epoch < req->epoch) v |= B8G_CTX_ERR_EPOCH_STALE;
  if (req->tenant_id != 0u && caller->tenant_id != 0u &&
      caller->tenant_id != req->tenant_id) {
    v |= B8G_CTX_ERR_TENANT;
  }

  /* 4. CISO Data Sovereignty (Lambda): private data cannot move to wider zone */
  if (((caller->flags | req->flags) & B8G_CTX_FLAG_PRIVATE_DATA) != 0u &&
      req->locality > caller->locality) {
    v |= B8G_CTX_ERR_LOCALITY;
  }

  /* 5. Persona Isolation (Omega): caller cannot escalate to higher persona */
  if (caller->persona < req->persona) v |= B8G_CTX_ERR_PERSONA;

  return v;
}

/* Algebraic Meet (C_eff = a ⊓ b): monotonic narrowing across all 7 axes. */
static inline b8g_context7_t b8g_context7_meet(const b8g_context7_t *a,
                                               const b8g_context7_t *b) {
  b8g_context7_t eff = {0};
  eff.boundary = b->boundary;
  eff.display = (a->display < b->display) ? a->display : b->display;
  eff.lifetime = (a->lifetime < b->lifetime) ? a->lifetime : b->lifetime;
  eff.transport = (a->transport == B8G_TRANSPORT_HTTP_LOCAL ||
                   b->transport == B8G_TRANSPORT_HTTP_LOCAL)
                      ? B8G_TRANSPORT_HTTP_LOCAL
                      : b->transport;
  eff.locality = (a->locality < b->locality) ? a->locality : b->locality;
  eff.persona = (a->persona < b->persona) ? a->persona : b->persona;
  eff.flags = (uint8_t)(a->flags | b->flags);
  eff.cap_mask = a->cap_mask & b->cap_mask;
  eff.epoch = (a->epoch > b->epoch) ? a->epoch : b->epoch;
  eff.tenant_id = (a->tenant_id != 0u) ? a->tenant_id : b->tenant_id;
  return eff;
}

/* Zero-overhead persona check: M_runtime(consumer) == M_app. */
static inline bool b8g_context7_attach_devops(const b8g_context7_t *ctx) {
  return ctx != NULL && ctx->persona >= B8G_PERSONA_DEVOPS;
}

/* Ready-to-use external guard state backed by C_eff + live revocation lock. */
typedef struct b8g_context7_guard {
  b8g_context7_t effective;
  uint64_t revoked_lock;
  uint32_t unloaded_count;
} b8g_context7_guard_t;

static inline uint32_t b8g_context7_gate_fn(void *ctx, uint64_t lock,
                                            uint64_t required_mask) {
  b8g_context7_guard_t *g = (b8g_context7_guard_t *)ctx;
  if (g == NULL) return B8G_GATE_DENY;
  if (lock != 0u && lock == g->revoked_lock) return B8G_GATE_REVOKED;
  /* Branchless constant-time capability gate */
  bool ok = ((g->effective.cap_mask & required_mask) ^ required_mask) == 0u;
  return ok ? B8G_GATE_ALLOW : B8G_GATE_DENY;
}

static inline void b8g_context7_unloaded_fn(void *ctx, uint32_t task_id,
                                            uint32_t generation) {
  (void)task_id;
  (void)generation;
  if (ctx != NULL) ((b8g_context7_guard_t *)ctx)->unloaded_count += 1u;
}

static inline b8g_guard_vtable_t b8g_context7_make_guard(b8g_context7_guard_t *state) {
  b8g_guard_vtable_t vt;
  b8g_vtable_header_init(&vt.header, B8G_GUARD_ABI_VERSION,
                         (uint32_t)sizeof(b8g_guard_vtable_t), 0u, 0u, 0u);
  vt.ctx = state;
  vt.gate = b8g_context7_gate_fn;
  vt.on_unloaded = b8g_context7_unloaded_fn;
  vt.rollback = NULL;
  return vt;
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_CONTEXT7_H */
