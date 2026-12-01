/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/stealify-demo.cpp - Reference StealifyLang C++20 Component.
 *
 * Reads like plain code: compile-time `wedge ^` proves disjoint capabilities,
 * and `mod.fn<...>` auto-deduces all ABI types for `b8g-cc --b8g-emit-mts`.
 */
#include "../stealify.hpp"

namespace {

uint32_t demo_cap_handler(void *, b8g_ring_entry_t *, void *) { return B8G_STATUS_OK; }

/* Compile-time disjoint capability proof via wedge (^). */
constexpr auto kDemoCaps =
    stealify::cap(1u, demo_cap_handler, nullptr, 0x100u, 0x01u) ^
    stealify::cap(2u, demo_cap_handler, nullptr, 0x200u, 0x02u);
static_assert(kDemoCaps.count == 2u, "wedge ^ must combine disjoint caps");

int64_t add(int64_t a, int64_t b) { return a + b; }

uint64_t latticeMeetMask(uint64_t a, uint64_t b) {
  return (stealify::Policy().caps(a) & stealify::Policy().caps(b)).raw.cap_mask;
}

uint32_t checkAdmissibility(uint64_t callerMask, uint64_t reqMask,
                            uint32_t callerDisplay, uint32_t reqDisplay) {
  auto caller = stealify::Policy().caps(callerMask).display(static_cast<uint8_t>(callerDisplay));
  auto req = stealify::Policy().caps(reqMask).display(static_cast<uint8_t>(reqDisplay));
  return caller.check(req);
}

const char *greet(const char *name) {
  static char buf[256];
  const char prefix[] = "stealify:";
  size_t i = 0;
  for (; prefix[i] != '\0'; ++i) buf[i] = prefix[i];
  for (size_t j = 0; name && name[j] != '\0' && i + 1u < sizeof(buf); ++j) buf[i++] = name[j];
  buf[i] = '\0';
  return buf;
}

} // namespace

STEALIFY_MODULE(stealify_demo, mod) {
  mod.constant("version", static_cast<int32_t>(1));
  mod.constant("lang", "stealify-cpp20-subset");
  mod.constant("capCount", static_cast<uint32_t>(kDemoCaps.count));
  mod.fn<add>("add");
  mod.fn<latticeMeetMask>("latticeMeetMask");
  mod.fn<checkAdmissibility>("checkAdmissibility");
  mod.fn<greet>("greet");
}
