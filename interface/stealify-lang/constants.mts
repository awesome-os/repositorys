/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/constants.mts
 *
 * Canonical, typed StealifyLang constants replacing C/C++ `#define` constant
 * macros across `kernel/b8g-abi.h`, `sysroot/include/b8g-si.h`, and
 * `sysroot/src/lattice-axes.h`.
 *
 * Zero preprocessor text pasting. Runs directly in JS/TS and compiles via
 * `b8g-build` into a verified `b8g_constants` OCI 1.1 container + class.
 */
import type { u32, u64 } from './types.mts';

/* --- Component ABI v2 & Versioned Vtables (b8g-abi.h) --- */
export const COMPONENT_API_VERSION: u32 = 2;
export const COMPONENT_MODULE_MAGIC: u32 = 0x4C4F4142; /* 'LOAB' */
export const COMPONENT_CAP_FLAG_PIPELINED: u32 = 1;
export const COMPONENT_CAP_FLAG_REVOKED: u32 = 2;

export const B8G_VTABLE_MAGIC_V3: u32 = 0x42384733; /* 'B8G3' */
export const B8G_VTABLE_HEADER_SIZE: u32 = 32;
export const B8G_ARENA_MAGIC_V3: u32 = 0x33564742; /* 'BGV3' */
export const B8G_ARENA_VERSION: u32 = 3;
export const B8G_GUARD_ABI_VERSION: u32 = 3;
export const B8G_TASK_SPEC_ABI_VERSION: u32 = 3;

export const B8G_TASK_STATE_UNUSED: u32 = 0;
export const B8G_TASK_STATE_LIVE: u32 = 1;

export const B8G_STATUS_OK: u32 = 0;
export const B8G_STATUS_NO_CAP: u32 = 1;
export const B8G_STATUS_DENIED: u32 = 2;
export const B8G_STATUS_REVOKED: u32 = 3;
export const B8G_STATUS_USER: u32 = 16;

export const B8G_GATE_ALLOW: u32 = 0;
export const B8G_GATE_DENY: u32 = 1;
export const B8G_GATE_REVOKED: u32 = 2;

/* --- B8G-SI 5 Orthogonal System Verbs (b8g-si.h) --- */
export const B8G_SI_CAP_CAS_READ: u64 = 1;
export const B8G_SI_CAP_STREAM_PUSH: u64 = 2;
export const B8G_SI_CAP_STREAM_PULL: u64 = 4;
export const B8G_SI_CAP_TIME: u64 = 8;
export const B8G_SI_CAP_ENTROPY: u64 = 16;
export const B8G_SI_CAP_RELEASE: u64 = 32;

export const B8G_SI_OP_CAS_READ: u32 = 1;
export const B8G_SI_OP_STREAM_PUSH: u32 = 2;
export const B8G_SI_OP_STREAM_PULL: u32 = 3;
export const B8G_SI_OP_TIME_NOW: u32 = 4;
export const B8G_SI_OP_ENTROPY: u32 = 5;
export const B8G_SI_OP_RELEASE: u32 = 6;

export const B8G_SI_ERR_EFAULT: u32 = 1;
export const B8G_SI_ERR_READONLY: u32 = 2;
export const B8G_SI_ERR_ENOSYS: u32 = 3;

/* --- Execution Policy 7 Axes & Admissibility Bits (b8g-lattice.h) --- */
export const B8G_BOUNDARY_HOST_WIN32: u32 = 0;
export const B8G_BOUNDARY_HOST_POSIX: u32 = 1;
export const B8G_BOUNDARY_WASI: u32 = 2;
export const B8G_BOUNDARY_BAREMETAL: u32 = 3;
export const B8G_BOUNDARY_REMOTE: u32 = 4;

export const B8G_DISPLAY_HEADLESS: u32 = 0;
export const B8G_DISPLAY_BACKGROUND: u32 = 1;
export const B8G_DISPLAY_INTERACTIVE: u32 = 2;
export const B8G_DISPLAY_SECTIUM_ART: u32 = 3;

export const B8G_LIFETIME_ONESHOT: u32 = 0;
export const B8G_LIFETIME_EPHEMERAL: u32 = 1;
export const B8G_LIFETIME_WARM_RAM: u32 = 2;
export const B8G_LIFETIME_DAEMON: u32 = 3;

export const B8G_TRANSPORT_ARENA: u32 = 0;
export const B8G_TRANSPORT_OS_PIPE: u32 = 1;
export const B8G_TRANSPORT_AF_VSOCK: u32 = 2;
export const B8G_TRANSPORT_CDP_PIPE: u32 = 3;
export const B8G_TRANSPORT_HTTP_LOCAL: u32 = 0xFF;

export const B8G_LOCALITY_LOCAL_RAM: u32 = 0;
export const B8G_LOCALITY_LAN: u32 = 1;
export const B8G_LOCALITY_REGION: u32 = 2;
export const B8G_LOCALITY_PUBLIC_EDGE: u32 = 3;

export const B8G_PERSONA_CONSUMER: u32 = 0;
export const B8G_PERSONA_CREATOR: u32 = 1;
export const B8G_PERSONA_DEVOPS: u32 = 2;
export const B8G_PERSONA_KERNEL_AUDIT: u32 = 3;

export const B8G_LATTICE_FLAG_PRIVATE_DATA: u32 = 1;
export const B8G_LATTICE_OK: u32 = 0;
export const B8G_LATTICE_ERR_DISPLAY: u32 = 1;
export const B8G_LATTICE_ERR_HTTP_IPC: u32 = 2;
export const B8G_LATTICE_ERR_CAPABILITY: u32 = 4;
export const B8G_LATTICE_ERR_EPOCH_STALE: u32 = 8;
export const B8G_LATTICE_ERR_LOCALITY: u32 = 16;
export const B8G_LATTICE_ERR_PERSONA: u32 = 32;
export const B8G_LATTICE_ERR_TENANT: u32 = 64;

/* --- Legacy WASI Preview 1 Compatibility (wasi-caps.h) --- */
export const B8G_WASI_CAP_STDIN: u64 = 4;
export const B8G_WASI_CAP_STDOUT: u64 = 2;
export const B8G_WASI_CAP_STDERR: u64 = 2;
export const B8G_WASI_CAP_CLOCK_MONO: u64 = 8;
export const B8G_WASI_CAP_RANDOM: u64 = 16;
export const B8G_WASI_CAP_FS_READ: u64 = 1;
export const B8G_WASI_CAP_FS_WRITE: u64 = 2;
export const B8G_WASI_CAP_EXIT: u64 = 32;

export const B8G_WASI_OP_FD_READ: u32 = 3;
export const B8G_WASI_OP_FD_WRITE: u32 = 2;
export const B8G_WASI_OP_CLOCK_TIME_GET: u32 = 4;
export const B8G_WASI_OP_RANDOM_GET: u32 = 5;
export const B8G_WASI_OP_PROC_EXIT: u32 = 6;

export const B8G_WASI_ESUCCESS: u32 = 0;
export const B8G_WASI_EACCES: u32 = 2;
export const B8G_WASI_EBADF: u32 = 8;
export const B8G_WASI_EFAULT: u32 = 21;
export const B8G_WASI_EINVAL: u32 = 28;
export const B8G_WASI_ENOSYS: u32 = 52;
export const B8G_WASI_EROFS: u32 = 69;
export const B8G_WASI_ENOTCAPABLE: u32 = 76;

/* --- B8G-ISA 32-bit Native Opcodes (b8g-isa.h) --- */
export const B8G_OP_HALT: u32 = 0x00;
export const B8G_OP_MOVI: u32 = 0x01;
export const B8G_OP_ADD: u32 = 0x02;
export const B8G_OP_SUB: u32 = 0x03;
export const B8G_OP_MUL: u32 = 0x04;
export const B8G_OP_AND: u32 = 0x05;
export const B8G_OP_OR: u32 = 0x06;
export const B8G_OP_XOR: u32 = 0x07;
export const B8G_OP_MOV: u32 = 0x08;
export const B8G_OP_SHL: u32 = 0x09;
export const B8G_OP_SHR: u32 = 0x0A;
export const B8G_OP_CLD: u32 = 0x10;
export const B8G_OP_CST: u32 = 0x11;
export const B8G_OP_CNARROW: u32 = 0x12;
export const B8G_OP_CWIPE: u32 = 0x13;
export const B8G_OP_GATE: u32 = 0x20;
export const B8G_OP_KICK: u32 = 0x21;
export const B8G_OP_JMP: u32 = 0x28;
export const B8G_OP_BEQ: u32 = 0x29;
export const B8G_OP_BNE: u32 = 0x2A;
export const B8G_OP_BLT: u32 = 0x2B;
export const B8G_OP_CALL: u32 = 0x2C;
export const B8G_OP_RET: u32 = 0x2D;
export const B8G_OP_QMUL: u32 = 0x30;
export const B8G_OP_QCONJ: u32 = 0x31;

/* --- RV64IM + custom-0 Hardware Adapter Opcodes --- */
export const RV64_OP_REG: u32 = 0x33;
export const RV64_OP_IMM: u32 = 0x13;
export const RV64_OP_JALR: u32 = 0x67;
export const RV64_OP_CUSTOM0: u32 = 0x0B;
export const RV64_REG_BASE: u32 = 10;
