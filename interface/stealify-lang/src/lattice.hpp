/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/lattice.hpp - Fluent C++20 wrapper over `b8g-lattice.h`.
 *
 * Provides `stealify::Policy` with zero-overhead monotonic meet (`a & b`) and
 * pre-materialization admissibility gating (`caller.check(req)`).
 */
#pragma once

#include <stdint.h>

#include "b8g-lattice.h"

namespace stealify {

struct Policy {
  b8g_lattice_t raw;

  constexpr Policy()
      : raw{B8G_BOUNDARY_HOST_WIN32,
            B8G_DISPLAY_HEADLESS,
            B8G_LIFETIME_EPHEMERAL,
            B8G_TRANSPORT_ARENA,
            B8G_LOCALITY_LOCAL_RAM,
            B8G_PERSONA_CONSUMER,
            0u,
            0u,
            0u,
            0u,
            0u} {}

  explicit constexpr Policy(b8g_lattice_t p) : raw(p) {}

  constexpr Policy boundary(uint8_t b) const { Policy o = *this; o.raw.boundary = b; return o; }
  constexpr Policy display(uint8_t d) const { Policy o = *this; o.raw.display = d; return o; }
  constexpr Policy lifetime(uint8_t l) const { Policy o = *this; o.raw.lifetime = l; return o; }
  constexpr Policy transport(uint8_t t) const { Policy o = *this; o.raw.transport = t; return o; }
  constexpr Policy locality(uint8_t loc) const { Policy o = *this; o.raw.locality = loc; return o; }
  constexpr Policy persona(uint8_t p) const { Policy o = *this; o.raw.persona = p; return o; }
  constexpr Policy caps(uint64_t mask) const { Policy o = *this; o.raw.cap_mask = mask; return o; }
  constexpr Policy epoch(uint64_t e) const { Policy o = *this; o.raw.epoch = e; return o; }
  constexpr Policy tenant(uint64_t id) const { Policy o = *this; o.raw.tenant_id = id; return o; }

  constexpr Policy private_data(bool enabled = true) const {
    Policy o = *this;
    o.raw.flags = enabled
                      ? static_cast<uint8_t>(o.raw.flags | B8G_LATTICE_FLAG_PRIVATE_DATA)
                      : static_cast<uint8_t>(o.raw.flags & ~B8G_LATTICE_FLAG_PRIVATE_DATA);
    return o;
  }

  /* Monotonic meet (a ⊓ b): combining policies only narrows authority. */
  inline Policy operator&(const Policy &rhs) const {
    return Policy(b8g_lattice_meet(&raw, &rhs.raw));
  }

  /* Returns B8G_LATTICE_OK (0) iff caller admits req, else violation mask. */
  inline uint32_t check(const Policy &req) const {
    return b8g_lattice_check_admissibility(&raw, &req.raw);
  }

  inline bool admissible(const Policy &req) const {
    return check(req) == B8G_LATTICE_OK;
  }
};

} // namespace stealify
