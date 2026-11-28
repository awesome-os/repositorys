/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * policy-axes.h - The 7 orthogonal execution axes and 32-byte b8g_policy_t.
 *
 * Joined by `include/b8g-policy.h`. Pure freestanding C11/C++20.
 */
#ifndef B8G_SYSROOT_SRC_POLICY_AXES_H
#define B8G_SYSROOT_SRC_POLICY_AXES_H

#include "b8g-abi.h"
#include "b8g-consts.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 7. Compact 32-byte execution policy carrying all 7 axes (B, D, L, T, k, L, O).
 * All axis enums and admissibility bits live centrally in `b8g-consts.h`
 * (mirrored 1-to-1 from `interface/stealify-lang/constants.mts`). */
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
