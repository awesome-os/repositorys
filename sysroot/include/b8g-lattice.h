/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * sysroot/include/b8g-lattice.h - First-Class Freestanding 7-Axis Lattice.
 *
 * Zero libc, zero OS headers. Parses `.b8g` `b8g.lattice` JSON directly on bare-metal
 * UEFI, Linux static ELF, WebAssembly, and native host, enforcing full monotonic
 * lattice admissibility (`b8g_lattice_check_admissibility`) and meet (`a ⊓ b`).
 */
#pragma once

#include "../src/lattice-axes.h"
#include "../../bootstrap-c/include/b8g-lattice-eval.h"
#include "../src/lattice-guard.h"
#include "../../bootstrap-c/include/b8g-lattice-tables.h"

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

static inline bool b8g_lattice_admit_json(const b8g_lattice_t *host_lat,
                                          const char *json, size_t jlen,
                                          b8g_lattice_t *out_eff,
                                          uint32_t *out_violations) {
  if (!host_lat || !json || jlen == 0u) {
    if (out_violations) *out_violations = B8G_LATTICE_ERR_PERSONA;
    return false;
  }
  b8g_lattice_t req = *host_lat;
  const char *v = NULL;
  size_t vl = 0u;
  if (!b8g_lat_find_str(json, jlen, "persona", &v, &vl)) {
    if (out_violations) *out_violations = B8G_LATTICE_ERR_PERSONA;
    return false;
  }
  req.persona = b8g_lattice_parse_persona(v, vl);
  if (b8g_lat_find_str(json, jlen, "display", &v, &vl))
    req.display = b8g_lattice_parse_display(v, vl);
  if (b8g_lat_find_str(json, jlen, "locality", &v, &vl))
    req.locality = b8g_lattice_parse_locality(v, vl);
  if (b8g_lat_find_str(json, jlen, "lifetime", &v, &vl))
    req.lifetime = b8g_lattice_parse_lifetime(v, vl);

  uint32_t viol = b8g_lattice_check_admissibility(host_lat, &req);
  if (out_violations) *out_violations = viol;
  if (viol != B8G_LATTICE_OK) return false;
  if (out_eff) *out_eff = b8g_lattice_meet(host_lat, &req);
  return true;
}
