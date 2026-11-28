/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * policy-admissibility.h - Pre-materialization admissibility gate.
 *
 * Verifies every invariant before a task is allowed to materialize:
 *   1. Visual reachability   (caller display >= required display)
 *   2. Local IPC purity      (B8G016 forbids local HTTP IPC)
 *   3. Capability & epoch    (caller covers required mask, epoch, tenant)
 *   4. Data sovereignty      (private data never leaves caller locality)
 *   5. Persona isolation     (caller cannot escalate persona plane)
 */
#ifndef B8G_SYSROOT_SRC_POLICY_ADMISSIBILITY_H
#define B8G_SYSROOT_SRC_POLICY_ADMISSIBILITY_H

#include "policy-axes.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline uint32_t b8g_policy_check_admissibility(const b8g_policy_t *caller,
                                                      const b8g_policy_t *req) {
  uint32_t violations = B8G_POLICY_OK;
  if (caller == NULL || req == NULL) return B8G_POLICY_ERR_CAPABILITY;

  if (caller->display < req->display) {
    violations |= B8G_POLICY_ERR_DISPLAY;
  }

  if (caller->transport == B8G_TRANSPORT_HTTP_LOCAL ||
      req->transport == B8G_TRANSPORT_HTTP_LOCAL) {
    violations |= B8G_POLICY_ERR_HTTP_IPC;
  }

  if (((caller->cap_mask & req->cap_mask) ^ req->cap_mask) != 0u) {
    violations |= B8G_POLICY_ERR_CAPABILITY;
  }
  if (caller->epoch < req->epoch) {
    violations |= B8G_POLICY_ERR_EPOCH_STALE;
  }
  if (req->tenant_id != 0u && caller->tenant_id != 0u &&
      caller->tenant_id != req->tenant_id) {
    violations |= B8G_POLICY_ERR_TENANT;
  }

  if (((caller->flags | req->flags) & B8G_POLICY_FLAG_PRIVATE_DATA) != 0u &&
      req->locality > caller->locality) {
    violations |= B8G_POLICY_ERR_LOCALITY;
  }

  if (caller->persona < req->persona) {
    violations |= B8G_POLICY_ERR_PERSONA;
  }

  return violations;
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_SRC_POLICY_ADMISSIBILITY_H */
