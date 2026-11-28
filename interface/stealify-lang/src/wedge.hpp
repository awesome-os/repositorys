/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/wedge.hpp - Compile-time disjoint capability algebra (`wedge ^`).
 *
 * Composing two capability sets with `^` verifies at compile time (`consteval`)
 * that no two pinned capability slots collide, then lowers straight to
 * `b8g_task_spec_t` with zero runtime overhead.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "b8g-abi.h"

namespace stealify {

namespace detail {
/* Non-constexpr trap: invoked only on a compile-time pinned slot collision. */
inline void stealify_wedge_slot_collision() {}
} // namespace detail

template <size_t N>
struct CapSet {
  static constexpr size_t count = N;
  b8g_cap_spec_t slots[N];

  constexpr b8g_task_spec_t to_task_spec(
      const component_module_descriptor_t *descriptor = nullptr,
      uint64_t schema_hash = 0u, uint64_t build_id = 0u,
      uint32_t initial_consumers = 1u) const {
    b8g_task_spec_t spec{};
    spec.header.magic = B8G_VTABLE_MAGIC_V3;
    spec.header.abi_version = B8G_TASK_SPEC_ABI_VERSION;
    spec.header.struct_size = static_cast<uint32_t>(sizeof(b8g_task_spec_t));
    spec.header.flags = 0u;
    spec.header.schema_hash = schema_hash;
    spec.header.build_id_lo = build_id;
    spec.descriptor = descriptor;
    spec.caps = slots;
    spec.cap_count = static_cast<uint32_t>(N);
    spec.initial_consumers = initial_consumers;
    return spec;
  }
};

constexpr CapSet<1> cap(uint32_t slot, b8g_cap_handler_fn handler,
                        void *ctx = nullptr, uint64_t lock = 0u,
                        uint64_t required_mask = 0u) {
  CapSet<1> set{{{slot, 0u, handler, ctx, lock, required_mask}}};
  return set;
}

template <size_t A, size_t B>
consteval CapSet<A + B> operator^(const CapSet<A> &lhs, const CapSet<B> &rhs) {
  CapSet<A + B> out{};
  for (size_t i = 0; i < A; ++i) out.slots[i] = lhs.slots[i];
  for (size_t j = 0; j < B; ++j) {
    if (rhs.slots[j].slot != 0u) {
      for (size_t i = 0; i < A; ++i) {
        if (lhs.slots[i].slot == rhs.slots[j].slot) {
          detail::stealify_wedge_slot_collision();
        }
      }
    }
    out.slots[A + j] = rhs.slots[j];
  }
  return out;
}

} // namespace stealify
