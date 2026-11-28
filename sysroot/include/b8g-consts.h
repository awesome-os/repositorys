/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * sysroot/include/b8g-consts.h - Central typed C11/C++20 constant registry.
 *
 * Mirrors `interface/stealify-lang/constants.mts` 1-to-1 using typed enums
 * (ZERO `#define` constant macros!). Freestanding, zero stdlib dependencies.
 */
#ifndef B8G_SYSROOT_CONSTS_H
#define B8G_SYSROOT_CONSTS_H

#ifdef __cplusplus
extern "C" {
#endif

/* --- 0. Component ABI v2, Versioned Vtables, Kernel Ring & B8G-SI --- */
enum {
  COMPONENT_API_VERSION      = 2,
  COMPONENT_MODULE_MAGIC     = 0x4C4F4142, /* 'LOAB' */
  COMPONENT_CAP_FLAG_PIPELINED = 1,
  COMPONENT_CAP_FLAG_REVOKED   = 2,

  B8G_VTABLE_MAGIC_V3        = 0x42384733, /* 'B8G3' */
  B8G_VTABLE_HEADER_SIZE     = 32,
  B8G_ARENA_MAGIC_V3         = 0x33564742, /* 'BGV3' */
  B8G_ARENA_VERSION          = 3,
  B8G_GUARD_ABI_VERSION      = 3,
  B8G_TASK_SPEC_ABI_VERSION  = 3,

  B8G_TASK_STATE_UNUSED      = 0,
  B8G_TASK_STATE_LIVE        = 1,

  B8G_STATUS_OK              = 0,
  B8G_STATUS_NO_CAP          = 1,
  B8G_STATUS_DENIED          = 2,
  B8G_STATUS_REVOKED         = 3,
  B8G_STATUS_USER            = 16,

  B8G_GATE_ALLOW             = 0,
  B8G_GATE_DENY              = 1,
  B8G_GATE_REVOKED           = 2,

  /* B8G-SI 5 orthogonal system verbs */
  B8G_SI_CAP_CAS_READ        = 1,
  B8G_SI_CAP_STREAM_PUSH     = 2,
  B8G_SI_CAP_STREAM_PULL     = 4,
  B8G_SI_CAP_TIME            = 8,
  B8G_SI_CAP_ENTROPY         = 16,
  B8G_SI_CAP_RELEASE         = 32,

  B8G_SI_OP_CAS_READ         = 1,
  B8G_SI_OP_STREAM_PUSH      = 2,
  B8G_SI_OP_STREAM_PULL      = 3,
  B8G_SI_OP_TIME_NOW         = 4,
  B8G_SI_OP_ENTROPY          = 5,
  B8G_SI_OP_RELEASE          = 6,

  B8G_SI_ERR_EFAULT          = 1,
  B8G_SI_ERR_READONLY        = 2,
  B8G_SI_ERR_ENOSYS          = 3
};

/* --- 1. Execution Policy 7 Axes & Admissibility Bits --- */
enum {
  /* ExecutionBoundary (B) */
  B8G_BOUNDARY_HOST_WIN32   = 0,
  B8G_BOUNDARY_HOST_POSIX   = 1,
  B8G_BOUNDARY_WASI         = 2,
  B8G_BOUNDARY_BAREMETAL    = 3,
  B8G_BOUNDARY_REMOTE       = 4,

  /* DisplayContext (D) — ordered by visual reachability rank */
  B8G_DISPLAY_HEADLESS      = 0,
  B8G_DISPLAY_BACKGROUND    = 1,
  B8G_DISPLAY_INTERACTIVE   = 2,
  B8G_DISPLAY_SECTIUM_ART   = 3,

  /* LifetimePolicy (L) */
  B8G_LIFETIME_ONESHOT      = 0,
  B8G_LIFETIME_EPHEMERAL    = 1,
  B8G_LIFETIME_WARM_RAM     = 2,
  B8G_LIFETIME_DAEMON       = 3,

  /* IpcTransport (T) — B8G016 forbids local HTTP IPC */
  B8G_TRANSPORT_ARENA       = 0,
  B8G_TRANSPORT_OS_PIPE     = 1,
  B8G_TRANSPORT_AF_VSOCK    = 2,
  B8G_TRANSPORT_CDP_PIPE    = 3,
  B8G_TRANSPORT_HTTP_LOCAL  = 0xFF,

  /* LocalityZone (Lambda) — ordered from strictest sovereignty to widest */
  B8G_LOCALITY_LOCAL_RAM    = 0,
  B8G_LOCALITY_LAN          = 1,
  B8G_LOCALITY_REGION       = 2,
  B8G_LOCALITY_PUBLIC_EDGE  = 3,

  /* PersonaPlane (Omega) — consumer = 0 => zero telemetry overhead */
  B8G_PERSONA_CONSUMER      = 0,
  B8G_PERSONA_CREATOR       = 1,
  B8G_PERSONA_DEVOPS        = 2,
  B8G_PERSONA_KERNEL_AUDIT  = 3,

  /* Policy flags & admissibility violation bitmask (0 = admissible) */
  B8G_POLICY_FLAG_PRIVATE_DATA = 1,
  B8G_POLICY_OK                = 0,
  B8G_POLICY_ERR_DISPLAY       = 1,
  B8G_POLICY_ERR_HTTP_IPC      = 2,
  B8G_POLICY_ERR_CAPABILITY    = 4,
  B8G_POLICY_ERR_EPOCH_STALE   = 8,
  B8G_POLICY_ERR_LOCALITY      = 16,
  B8G_POLICY_ERR_PERSONA       = 32,
  B8G_POLICY_ERR_TENANT        = 64
};

/* --- 2. Legacy WASI Preview 1 Compatibility Constants --- */
enum {
  B8G_WASI_CAP_STDIN         = 4,
  B8G_WASI_CAP_STDOUT        = 2,
  B8G_WASI_CAP_STDERR        = 2,
  B8G_WASI_CAP_CLOCK_MONO    = 8,
  B8G_WASI_CAP_RANDOM        = 16,
  B8G_WASI_CAP_FS_READ       = 1,
  B8G_WASI_CAP_FS_WRITE      = 2,
  B8G_WASI_CAP_EXIT          = 32,

  B8G_WASI_OP_FD_READ        = 3,
  B8G_WASI_OP_FD_WRITE       = 2,
  B8G_WASI_OP_CLOCK_TIME_GET = 4,
  B8G_WASI_OP_RANDOM_GET     = 5,
  B8G_WASI_OP_PROC_EXIT      = 6,

  B8G_WASI_ESUCCESS          = 0,
  B8G_WASI_EACCES            = 2,
  B8G_WASI_EBADF             = 8,
  B8G_WASI_EFAULT            = 21,
  B8G_WASI_EINVAL            = 28,
  B8G_WASI_ENOSYS            = 52,
  B8G_WASI_EROFS             = 69,
  B8G_WASI_ENOTCAPABLE       = 76
};

/* --- 3. RV64IM + custom-0 Hardware Adapter Constants --- */
enum {
  RV64_OP_REG     = 0x33,
  RV64_OP_IMM     = 0x13,
  RV64_OP_JALR    = 0x67,
  RV64_OP_CUSTOM0 = 0x0B,
  RV64_REG_BASE   = 10
};

#ifdef __cplusplus
}
#endif

#endif /* B8G_SYSROOT_CONSTS_H */
