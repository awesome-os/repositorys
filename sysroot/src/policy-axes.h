/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * policy-axes.h - The 7 orthogonal execution axes and 32-byte b8g_policy_t.
 *
 * Joined by `include/b8g-policy.h`. Pure freestanding C11/C++20.
 */
#ifndef B8G_SYSROOT_SRC_POLICY_AXES_H
#define B8G_SYSROOT_SRC_POLICY_AXES_H

#include "b8g-abi.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1. ExecutionBoundary (B) */
#define B8G_BOUNDARY_HOST_WIN32  0u
#define B8G_BOUNDARY_HOST_POSIX  1u
#define B8G_BOUNDARY_WASI        2u
#define B8G_BOUNDARY_BAREMETAL   3u
#define B8G_BOUNDARY_REMOTE      4u

/* 2. DisplayContext (D) — ordered by visual reachability rank */
#define B8G_DISPLAY_HEADLESS     0u
#define B8G_DISPLAY_BACKGROUND   1u
#define B8G_DISPLAY_INTERACTIVE  2u
#define B8G_DISPLAY_SECTIUM_ART  3u

/* 3. LifetimePolicy (L) */
#define B8G_LIFETIME_ONESHOT     0u
#define B8G_LIFETIME_EPHEMERAL   1u
#define B8G_LIFETIME_WARM_RAM    2u
#define B8G_LIFETIME_DAEMON      3u

/* 4. IpcTransport (T) — B8G016 forbids local HTTP IPC */
#define B8G_TRANSPORT_ARENA      0u
#define B8G_TRANSPORT_OS_PIPE    1u
#define B8G_TRANSPORT_AF_VSOCK   2u
#define B8G_TRANSPORT_CDP_PIPE   3u
#define B8G_TRANSPORT_HTTP_LOCAL 0xFFu /* forbidden by B8G016 */

/* 5. LocalityZone (Lambda) — ordered from strictest sovereignty to widest */
#define B8G_LOCALITY_LOCAL_RAM   0u
#define B8G_LOCALITY_LAN         1u
#define B8G_LOCALITY_REGION      2u
#define B8G_LOCALITY_PUBLIC_EDGE 3u

/* 6. PersonaPlane (Omega) — consumer = 0 => zero telemetry overhead */
#define B8G_PERSONA_CONSUMER     0u
#define B8G_PERSONA_CREATOR      1u
#define B8G_PERSONA_DEVOPS       2u
#define B8G_PERSONA_KERNEL_AUDIT 3u

/* Policy flags */
#define B8G_POLICY_FLAG_PRIVATE_DATA (1u << 0)

/* Admissibility violation bitmask (0 = admissible) */
#define B8G_POLICY_OK                0u
#define B8G_POLICY_ERR_DISPLAY       (1u << 0) /* caller cannot render req display */
#define B8G_POLICY_ERR_HTTP_IPC      (1u << 1) /* B8G016 local HTTP IPC forbidden  */
#define B8G_POLICY_ERR_CAPABILITY    (1u << 2) /* caller lacks required caps       */
#define B8G_POLICY_ERR_EPOCH_STALE   (1u << 3) /* caller epoch < required          */
#define B8G_POLICY_ERR_LOCALITY      (1u << 4) /* private data leaves local zone   */
#define B8G_POLICY_ERR_PERSONA       (1u << 5) /* persona privilege escalation     */
#define B8G_POLICY_ERR_TENANT        (1u << 6) /* cross-tenant isolation break     */

/* 7. Compact 32-byte execution policy carrying all 7 axes (B, D, L, T, k, L, O) */
typedef struct b8g_policy {
  uint8_t boundary;
  uint8_t display;
  uint8_t lifetime;
  uint8_t transport;
  uint8_t locality;
  uint8_t persona;
  uint8_t flags;
  uint8_t reserved;
  uint64_t cap_mask;  /* granted or required capability bitmask */
  uint64_t epoch;     /* monotonic epoch fence                  */
  uint64_t tenant_id; /* 0 = wildcard/system, else tenant id    */
} b8g_policy_t;

B8G_STATIC_ASSERT(sizeof(b8g_policy_t) == 32u, "b8g_policy_t must be 32 bytes");

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_SRC_POLICY_AXES_H */
