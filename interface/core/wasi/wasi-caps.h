/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * wasi-caps.h - Legacy WASI Preview 1 compatibility layer mapped onto B8G-SI.
 *
 * Maps WASI capability bits and ring opcodes directly onto the 5 native
 * B8G-SI verbs in `sysroot/include/b8g-si.h`, adding only POSIX-WASI errno
 * translation.
 */
#ifndef B8G_INTERFACE_WASI_CAPS_H
#define B8G_INTERFACE_WASI_CAPS_H

#include "b8g-si.h"

#ifdef __cplusplus
extern "C" {
#endif

/* WASI capability bits aliased directly onto B8G-SI capability bits. */
#define B8G_WASI_CAP_STDIN       B8G_SI_CAP_STREAM_PULL
#define B8G_WASI_CAP_STDOUT      B8G_SI_CAP_STREAM_PUSH
#define B8G_WASI_CAP_STDERR      B8G_SI_CAP_STREAM_PUSH
#define B8G_WASI_CAP_CLOCK_MONO  B8G_SI_CAP_TIME
#define B8G_WASI_CAP_RANDOM      B8G_SI_CAP_ENTROPY
#define B8G_WASI_CAP_FS_READ     B8G_SI_CAP_CAS_READ
#define B8G_WASI_CAP_FS_WRITE    B8G_SI_CAP_STREAM_PUSH
#define B8G_WASI_CAP_EXIT        B8G_SI_CAP_RELEASE

/* WASI opcodes mapped 1:1 onto B8G-SI opcodes. */
#define B8G_WASI_OP_FD_READ         B8G_SI_OP_STREAM_PULL
#define B8G_WASI_OP_FD_WRITE        B8G_SI_OP_STREAM_PUSH
#define B8G_WASI_OP_CLOCK_TIME_GET  B8G_SI_OP_TIME_NOW
#define B8G_WASI_OP_RANDOM_GET      B8G_SI_OP_ENTROPY
#define B8G_WASI_OP_PROC_EXIT       B8G_SI_OP_RELEASE

/* Standard WASI Preview 1 errno values. */
#define B8G_WASI_ESUCCESS     0u
#define B8G_WASI_EACCES       2u
#define B8G_WASI_EBADF        8u
#define B8G_WASI_EFAULT       21u
#define B8G_WASI_EINVAL       28u
#define B8G_WASI_ENOSYS       52u
#define B8G_WASI_EROFS        69u
#define B8G_WASI_ENOTCAPABLE  76u

/* Maps a kernel + B8G-SI completion status to a WASI Preview 1 errno. */
static inline uint16_t b8g_wasi_status_to_errno(uint32_t status) {
  if (status == B8G_STATUS_OK) return B8G_WASI_ESUCCESS;
  if (status == B8G_STATUS_NO_CAP) return B8G_WASI_ENOTCAPABLE;
  if (status == B8G_STATUS_DENIED) return B8G_WASI_EACCES;
  if (status == B8G_STATUS_REVOKED) return B8G_WASI_ENOTCAPABLE;
  if (status == B8G_STATUS_USER + B8G_SI_ERR_EFAULT) return B8G_WASI_EFAULT;
  if (status == B8G_STATUS_USER + B8G_SI_ERR_READONLY) return B8G_WASI_EROFS;
  if (status == B8G_STATUS_USER + B8G_SI_ERR_ENOSYS) return B8G_WASI_ENOSYS;
  return B8G_WASI_EINVAL;
}

#ifdef __cplusplus
}
#endif

#endif /* B8G_INTERFACE_WASI_CAPS_H */
