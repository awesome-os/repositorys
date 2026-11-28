/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * sysroot/include/b8g-lattice.h - First-Class Freestanding 7-Axis Policy Lattice.
 *
 * Zero libc, zero OS headers. Parses `.b8g` `b8g.policy` JSON directly on bare-metal
 * UEFI, Linux static ELF, WebAssembly, and native host, enforcing full monotonic
 * lattice admissibility (`b8g_policy_check_admissibility`) and meet (`a ⊓ b`).
 */
#pragma once

#include "b8g-policy.h"

static inline bool b8g_lat_streq(const char *a, size_t alen, const char *lit) {
  size_t i = 0u;
  while (i < alen && lit[i] != '\0') {
    if (a[i] != lit[i]) return false;
    ++i;
  }
  return i == alen && lit[i] == '\0';
}

static inline uint8_t b8g_lattice_parse_display(const char *s, size_t len) {
  if (b8g_lat_streq(s, len, "headless"))    return B8G_DISPLAY_HEADLESS;
  if (b8g_lat_streq(s, len, "background"))  return B8G_DISPLAY_BACKGROUND;
  if (b8g_lat_streq(s, len, "interactive")) return B8G_DISPLAY_INTERACTIVE;
  if (b8g_lat_streq(s, len, "sectium-art")) return B8G_DISPLAY_SECTIUM_ART;
  return B8G_DISPLAY_SECTIUM_ART; /* fail closed */
}

static inline uint8_t b8g_lattice_parse_locality(const char *s, size_t len) {
  if (b8g_lat_streq(s, len, "local-ram"))   return B8G_LOCALITY_LOCAL_RAM;
  if (b8g_lat_streq(s, len, "lan"))         return B8G_LOCALITY_LAN;
  if (b8g_lat_streq(s, len, "region"))      return B8G_LOCALITY_REGION;
  if (b8g_lat_streq(s, len, "public-edge")) return B8G_LOCALITY_PUBLIC_EDGE;
  return B8G_LOCALITY_PUBLIC_EDGE; /* fail closed */
}

static inline uint8_t b8g_lattice_parse_persona(const char *s, size_t len) {
  if (b8g_lat_streq(s, len, "consumer"))     return B8G_PERSONA_CONSUMER;
  if (b8g_lat_streq(s, len, "creator"))      return B8G_PERSONA_CREATOR;
  if (b8g_lat_streq(s, len, "devops"))       return B8G_PERSONA_DEVOPS;
  if (b8g_lat_streq(s, len, "kernel-audit")) return B8G_PERSONA_KERNEL_AUDIT;
  return B8G_PERSONA_KERNEL_AUDIT; /* fail closed */
}

static inline uint8_t b8g_lattice_parse_lifetime(const char *s, size_t len) {
  if (b8g_lat_streq(s, len, "oneshot"))   return B8G_LIFETIME_ONESHOT;
  if (b8g_lat_streq(s, len, "ephemeral")) return B8G_LIFETIME_EPHEMERAL;
  if (b8g_lat_streq(s, len, "warm-ram"))  return B8G_LIFETIME_WARM_RAM;
  if (b8g_lat_streq(s, len, "daemon"))    return B8G_LIFETIME_DAEMON;
  return B8G_LIFETIME_DAEMON; /* fail closed */
}

static inline bool b8g_lat_find_str(const char *json, size_t jlen, const char *key,
                                    const char **out_val, size_t *out_len) {
  size_t klen = 0u;
  while (key[klen] != '\0') ++klen;
  for (size_t i = 0u; i + klen + 3u < jlen; ++i) {
    if (json[i] != '"') continue;
    if (i + 1u + klen >= jlen || json[i + 1u + klen] != '"') continue;
    if (!b8g_lat_streq(json + i + 1u, klen, key)) continue;
    size_t p = i + 2u + klen;
    while (p < jlen && (json[p] == ' ' || json[p] == ':' || json[p] == '\t')) ++p;
    if (p >= jlen || json[p] != '"') continue;
    size_t vstart = p + 1u;
    size_t vend = vstart;
    while (vend < jlen && json[vend] != '"') ++vend;
    if (vend >= jlen) return false;
    *out_val = json + vstart;
    *out_len = vend - vstart;
    return true;
  }
  return false;
}

static inline bool b8g_lattice_admit_json(const b8g_policy_t *host_pol,
                                          const char *json, size_t jlen,
                                          b8g_policy_t *out_eff,
                                          uint32_t *out_violations) {
  if (!host_pol || !json || jlen == 0u) {
    if (out_violations) *out_violations = B8G_POLICY_ERR_PERSONA;
    return false;
  }
  b8g_policy_t req = *host_pol;
  const char *v = NULL;
  size_t vl = 0u;
  if (!b8g_lat_find_str(json, jlen, "persona", &v, &vl)) {
    if (out_violations) *out_violations = B8G_POLICY_ERR_PERSONA;
    return false;
  }
  req.persona = b8g_lattice_parse_persona(v, vl);
  if (b8g_lat_find_str(json, jlen, "display", &v, &vl))
    req.display = b8g_lattice_parse_display(v, vl);
  if (b8g_lat_find_str(json, jlen, "locality", &v, &vl))
    req.locality = b8g_lattice_parse_locality(v, vl);
  if (b8g_lat_find_str(json, jlen, "lifetime", &v, &vl))
    req.lifetime = b8g_lattice_parse_lifetime(v, vl);

  uint32_t viol = b8g_policy_check_admissibility(host_pol, &req);
  if (out_violations) *out_violations = viol;
  if (viol != B8G_POLICY_OK) return false;
  if (out_eff) *out_eff = b8g_policy_meet(host_pol, &req);
  return true;
}
