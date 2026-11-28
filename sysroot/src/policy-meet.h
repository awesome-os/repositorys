/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * policy-meet.h - Monotonic policy narrowing (effective = a ⊓ b).
 *
 * Combining two policies can only shrink authority: lower display rank,
 * shorter lifetime, stricter locality, lower persona, intersected caps,
 * and higher epoch fence.
 */
#ifndef B8G_SYSROOT_SRC_POLICY_MEET_H
#define B8G_SYSROOT_SRC_POLICY_MEET_H

#include "policy-axes.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline b8g_policy_t b8g_policy_meet(const b8g_policy_t *a,
                                           const b8g_policy_t *b) {
  b8g_policy_t eff;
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
  eff.reserved = 0u;
  eff.cap_mask = a->cap_mask & b->cap_mask;
  eff.epoch = (a->epoch > b->epoch) ? a->epoch : b->epoch;
  eff.tenant_id = (a->tenant_id != 0u) ? a->tenant_id : b->tenant_id;
  return eff;
}

/* Zero-overhead persona check: consumer tasks attach zero DevOps telemetry. */
static inline bool b8g_policy_attach_devops(const b8g_policy_t *policy) {
  return policy != NULL && policy->persona >= B8G_PERSONA_DEVOPS;
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_SRC_POLICY_MEET_H */
