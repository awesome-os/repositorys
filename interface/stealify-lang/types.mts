/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/types.mts
 *
 * Zero-cost erasable machine scalar aliases for StealifyLang `.mts` sources.
 * Erased completely in JS/Node dev mode; lowered to exact C11 integer/float
 * widths (`int32_t`, `uint32_t`, `int64_t`, `uint64_t`, `double`, `bool`) by
 * `holo-build`.
 */
export type bool = boolean;
export type i32 = number;
export type u32 = number;
export type i64 = number;
export type u64 = number;
export type f64 = number;
