/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/core/wasi/wasi-host.mts
 *
 * Pure, auditable, zero-@ StealifyLang WASI Preview 1 compatibility helpers
 * mapped onto B8G-SI verbs and hardware capability gates.
 *
 * Mirrors `wasi-caps.h` and `wasi-host.c` as standalone leaf functions so each
 * export compiles into an `application/vnd.b8g.fn.v1` CAS blob on the Tier-1
 * x86_64 JIT and runs natively in Node.js with zero build step.
 */
import type { u32, u64 } from '../../stealify-lang/types.mts';
import {
  B8G_STATUS_OK,
  B8G_STATUS_NO_CAP,
  B8G_STATUS_DENIED,
  B8G_STATUS_REVOKED,
  B8G_STATUS_USER,
  B8G_SI_ERR_EFAULT,
  B8G_SI_ERR_READONLY,
  B8G_SI_ERR_ENOSYS,
  B8G_SI_OP_STREAM_PUSH,
  B8G_SI_OP_STREAM_PULL,
  B8G_SI_OP_TIME_NOW,
  B8G_SI_OP_ENTROPY,
  B8G_SI_OP_RELEASE,
  B8G_WASI_CAP_FS_READ,
  B8G_WASI_CAP_FS_WRITE,
  B8G_WASI_CAP_CLOCK_MONO,
  B8G_WASI_CAP_RANDOM,
  B8G_WASI_CAP_EXIT,
  B8G_WASI_OP_FD_READ,
  B8G_WASI_OP_FD_WRITE,
  B8G_WASI_OP_CLOCK_TIME_GET,
  B8G_WASI_OP_RANDOM_GET,
  B8G_WASI_OP_PROC_EXIT,
  B8G_WASI_ESUCCESS,
  B8G_WASI_EACCES,
  B8G_WASI_EFAULT,
  B8G_WASI_EINVAL,
  B8G_WASI_ENOSYS,
  B8G_WASI_EROFS,
  B8G_WASI_ENOTCAPABLE,
} from '../../stealify-lang/constants.mts';

/**
 * Maps a kernel + B8G-SI completion status to a WASI Preview 1 errno.
 * Exact 1-to-1 match of `b8g_wasi_status_to_errno` in `wasi-caps.h`.
 */
export function wasiStatusToErrno(status: u32): u32 {
  if (status === B8G_STATUS_OK) {
    return B8G_WASI_ESUCCESS;
  }
  if (status === B8G_STATUS_NO_CAP) {
    return B8G_WASI_ENOTCAPABLE;
  }
  if (status === B8G_STATUS_DENIED) {
    return B8G_WASI_EACCES;
  }
  if (status === B8G_STATUS_REVOKED) {
    return B8G_WASI_ENOTCAPABLE;
  }
  if (status === B8G_STATUS_USER + B8G_SI_ERR_EFAULT) {
    return B8G_WASI_EFAULT;
  }
  if (status === B8G_STATUS_USER + B8G_SI_ERR_READONLY) {
    return B8G_WASI_EROFS;
  }
  if (status === B8G_STATUS_USER + B8G_SI_ERR_ENOSYS) {
    return B8G_WASI_ENOSYS;
  }
  return B8G_WASI_EINVAL;
}

/**
 * Maps a WASI Preview 1 ring opcode to its required `B8G_WASI_CAP_*` bitmask.
 */
export function wasiFdCapRequired(op: u32): u64 {
  if (op === B8G_WASI_OP_FD_READ) {
    return B8G_WASI_CAP_FS_READ;
  }
  if (op === B8G_WASI_OP_FD_WRITE) {
    return B8G_WASI_CAP_FS_WRITE;
  }
  if (op === B8G_WASI_OP_CLOCK_TIME_GET) {
    return B8G_WASI_CAP_CLOCK_MONO;
  }
  if (op === B8G_WASI_OP_RANDOM_GET) {
    return B8G_WASI_CAP_RANDOM;
  }
  if (op === B8G_WASI_OP_PROC_EXIT) {
    return B8G_WASI_CAP_EXIT;
  }
  return 0;
}

/**
 * Validates that a legacy WASI file descriptor is within `[0, maxFds)`.
 */
export function wasiFdValid(fd: u32, maxFds: u32): u32 {
  if (fd < maxFds) {
    return 1;
  }
  return 0;
}

/**
 * Maps a WASI Preview 1 opcode onto its underlying B8G-SI ring opcode.
 */
export function wasiOpToSiOp(wasiOp: u32): u32 {
  if (wasiOp === B8G_WASI_OP_FD_READ) {
    return B8G_SI_OP_STREAM_PULL;
  }
  if (wasiOp === B8G_WASI_OP_FD_WRITE) {
    return B8G_SI_OP_STREAM_PUSH;
  }
  if (wasiOp === B8G_WASI_OP_CLOCK_TIME_GET) {
    return B8G_SI_OP_TIME_NOW;
  }
  if (wasiOp === B8G_WASI_OP_RANDOM_GET) {
    return B8G_SI_OP_ENTROPY;
  }
  if (wasiOp === B8G_WASI_OP_PROC_EXIT) {
    return B8G_SI_OP_RELEASE;
  }
  return 0;
}

/**
 * Hardware 1-cycle capability gate (`B8G_OP_GATE` peephole):
 * returns `B8G_WASI_ESUCCESS` if all bits in `requiredCaps` are present in
 * `grantedCaps`, otherwise `B8G_WASI_ENOTCAPABLE`.
 */
export function wasiCheckRights(grantedCaps: u64, requiredCaps: u64): u32 {
  if (((grantedCaps & requiredCaps) ^ requiredCaps) === 0) {
    return B8G_WASI_ESUCCESS;
  }
  return B8G_WASI_ENOTCAPABLE;
}
