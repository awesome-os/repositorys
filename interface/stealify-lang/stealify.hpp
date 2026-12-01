/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * stealify.hpp - Outer narrative entry for the StealifyLang C++20 Subset.
 *
 * Built for `-std=c++20 -fno-exceptions -fno-rtti` with zero STL:
 *   1. Frozen B8G Component ABI (`b8g-abi.hpp`)
 *   2. Execution Policy & monotonic meet (`src/lattice.hpp`)
 *   3. Compile-time disjoint capability wedge `^` (`src/wedge.hpp`)
 *   4. Zero-boilerplate compile-time function binder (`src/bind.hpp`)
 */
#pragma once

#include "b8g-abi.hpp"
#include "src/lattice.hpp"
#include "src/wedge.hpp"
#include "src/bind.hpp"
