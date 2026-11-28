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
#include "b8g-consts.h"

#ifdef __cplusplus
extern "C" {
#endif

/* All B8G_WASI_* capability bits, opcodes, and errno values live centrally in
 * `sysroot/include/b8g-consts.h` (mirrored from `interface/stealify-lang/constants.mts`). */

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
