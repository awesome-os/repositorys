/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-policy.h - AwesomeOs Execution Policy & Admissibility Gate.
 *
 * Read top-to-bottom like a short book:
 *   1. Define the 7 orthogonal execution axes and 32-byte `b8g_policy_t`.
 *   2. Check whether a caller policy admits a requested policy.
 *   3. Narrow two policies monotonically via meet (`a ⊓ b`).
 *   4. Bind the resulting effective policy into the kernel's `b8g_guard_vtable_t`.
 *
 * Pure freestanding C11/C++20, zero dependencies beyond `b8g-abi.h`.
 */
#ifndef B8G_SYSROOT_POLICY_H
#define B8G_SYSROOT_POLICY_H

#include "../src/policy-axes.h"
#include "../src/policy-admissibility.h"
#include "../src/policy-meet.h"
#include "../src/policy-guard.h"

#endif /* B8G_SYSROOT_POLICY_H */
