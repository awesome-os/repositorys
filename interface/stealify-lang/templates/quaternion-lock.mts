/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * templates/quaternion-lock.mts - Masterpiece Template 5:
 * S^3 Quaternion State Lock & Exact Conjugate Rollback Math.
 *
 * Mirrors the hardware `B8G_OP_QMUL` / `B8G_OP_QCONJ` primitives in
 * `kernel/b8g-isa.h` and `kernel/b8g-cpu.c` in pure erasable StealifyLang.
 */
import type { f64, u32 } from '../types.mts';

export function quatNormSq(w: f64, x: f64, y: f64, z: f64): f64 {
  return w * w + x * x + y * y + z * z;
}

export function quatMulW(
  aw: f64, ax: f64, ay: f64, az: f64,
  bw: f64, bx: f64, by: f64, bz: f64,
): f64 {
  return aw * bw - ax * bx - ay * by - az * bz;
}

export function quatIsUnit(w: f64, x: f64, y: f64, z: f64): u32 {
  let n: f64 = quatNormSq(w, x, y, z);
  let diff: f64 = n - 1.0;
  if (diff < 0.0) {
    diff = 0.0 - diff;
  }
  if (diff < 0.000001) {
    return 1;
  }
  return 0;
}
