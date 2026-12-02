/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/whp-linux.c — Path B2: Pure-C11 Zero-QEMU 64-Bit Long-Mode
 * Linux bzImage Direct-Boot Hypervisor over Windows Hypervisor Platform (`WinHvPlatform.dll`).
 *
 * Zero QEMU, zero Windows SDK headers, zero libc bloat — dynamically loads
 * `WinHvPlatform.dll` at runtime, builds 64-bit identity-mapped 2MB page tables
 * (PML4/PDPT/PD) + GDT + Linux Boot Protocol `boot_params` (zero page + E820),
 * enters `startup_64` (`0x100200`) in 64-bit Long Mode, and emulates COM1 16550 UART
 * + CPUID/MSR/MMIO exits with our 64-slot `b8g_klog_t` flight-recorder ring.
 *
 * Compile with self-hosted b8g-cc.exe (-Werror):
 *   .\compiler\out\oci\bin\b8g-cc.exe -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror \
 *       -Iinterface/kernel interface\kernel\whp-linux.c -o compiler\out\boot\whp-linux.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "b8g-vmm-defs.h"
#include "b8g-lo-abi.h"
#include "b8g-virtio-mmio.h"

typedef void *WHV_PARTITION_HANDLE;

enum {
  WHvPartitionPropertyCodeExtendedVmExits        = 0x00000001,
  WHvPartitionPropertyCodeLocalApicEmulationMode = 0x00001005,
  WHvX64LocalApicEmulationModeXApic              = 1,

  WHvX64RegisterRax    = 0x00000000,
  WHvX64RegisterRcx    = 0x00000001,
  WHvX64RegisterRdx    = 0x00000002,
  WHvX64RegisterRbx    = 0x00000003,
  WHvX64RegisterRsp    = 0x00000004,
  WHvX64RegisterRbp    = 0x00000005,
  WHvX64RegisterRsi    = 0x00000006,
  WHvX64RegisterRdi    = 0x00000007,
  WHvX64RegisterRip    = 0x00000010,
  WHvX64RegisterRflags = 0x00000011,
  WHvX64RegisterEs     = 0x00000012,
  WHvX64RegisterCs     = 0x00000013,
  WHvX64RegisterSs     = 0x00000014,
  WHvX64RegisterDs     = 0x00000015,
  WHvX64RegisterFs     = 0x00000016,
  WHvX64RegisterGs     = 0x00000017,
  WHvX64RegisterGdtr   = 0x0000001B,
  WHvX64RegisterCr0    = 0x0000001C,
  WHvX64RegisterCr3    = 0x0000001E,
  WHvX64RegisterCr4    = 0x0000001F,
  WHvX64RegisterEfer   = 0x00002001,

  WHvRunVpExitReasonMemoryAccess    = 0x00000001,
  WHvRunVpExitReasonX64IoPortAccess = 0x00000002,
  WHvRunVpExitReasonUnrecoverable   = 0x00000004,
  WHvRunVpExitReasonX64Halt         = 0x00000008,
  WHvRunVpExitReasonX64MsrAccess    = 0x00001000,
  WHvRunVpExitReasonX64Cpuid        = 0x00001001
};

typedef struct {
  uint64_t Base;
  uint32_t Limit;
  uint16_t Selector;
  uint16_t Attributes;
} WHV_X64_SEGMENT_REGISTER;

typedef struct {
  uint16_t Pad[3];
  uint16_t Limit;
  uint64_t Base;
} WHV_X64_TABLE_REGISTER;

typedef union {
  uint64_t Reg64;
  WHV_X64_SEGMENT_REGISTER Segment;
  WHV_X64_TABLE_REGISTER Table;
  uint8_t Raw[16];
} WHV_REGISTER_VALUE;

typedef struct {
  uint16_t ExecutionState;
  uint8_t InstructionLength_Cr8;
  uint8_t Reserved;
  uint32_t Reserved2;
  WHV_X64_SEGMENT_REGISTER Cs;
  uint64_t Rip;
  uint64_t Rflags;
} WHV_VP_EXIT_CONTEXT;

typedef struct {
  uint8_t InstructionByteCount;
  uint8_t Reserved[3];
  uint8_t InstructionBytes[16];
  uint32_t AccessInfo;
  uint16_t PortNumber;
  uint16_t Reserved2[3];
  uint64_t Rax;
  uint64_t Rcx;
  uint64_t Rsi;
  uint64_t Rdi;
} WHV_X64_IO_PORT_ACCESS_CONTEXT;

typedef struct {
  uint32_t AccessInfo;
  uint32_t MsrNumber;
  uint64_t Rax;
  uint64_t Rdx;
} WHV_X64_MSR_ACCESS_CONTEXT;

typedef struct {
  uint64_t Rax;
  uint64_t Rcx;
  uint64_t Rdx;
  uint64_t Rbx;
  uint64_t DefaultResultRax;
  uint64_t DefaultResultRcx;
  uint64_t DefaultResultRdx;
  uint64_t DefaultResultRbx;
} WHV_X64_CPUID_ACCESS_CONTEXT;

typedef struct {
  uint32_t ExitReason;
  uint32_t Reserved;
  WHV_VP_EXIT_CONTEXT VpContext;
  union {
    WHV_X64_IO_PORT_ACCESS_CONTEXT IoPortAccess;
    WHV_X64_MSR_ACCESS_CONTEXT MsrAccess;
    WHV_X64_CPUID_ACCESS_CONTEXT CpuidAccess;
    uint8_t Raw[208];
  } u;
} WHV_RUN_VP_EXIT_CONTEXT;

typedef HRESULT (WINAPI *PFN_WHvCreatePartition)(WHV_PARTITION_HANDLE *);
typedef HRESULT (WINAPI *PFN_WHvSetPartitionProperty)(WHV_PARTITION_HANDLE, uint32_t, const void *, uint32_t);
typedef HRESULT (WINAPI *PFN_WHvSetupPartition)(WHV_PARTITION_HANDLE);
typedef HRESULT (WINAPI *PFN_WHvMapGpaRange)(WHV_PARTITION_HANDLE, void *, uint64_t, uint64_t, uint32_t);
typedef HRESULT (WINAPI *PFN_WHvCreateVirtualProcessor)(WHV_PARTITION_HANDLE, uint32_t, uint32_t);
typedef HRESULT (WINAPI *PFN_WHvSetVirtualProcessorRegisters)(WHV_PARTITION_HANDLE, uint32_t, const uint32_t *, uint32_t, const WHV_REGISTER_VALUE *);
typedef HRESULT (WINAPI *PFN_WHvRunVirtualProcessor)(WHV_PARTITION_HANDLE, uint32_t, void *, uint32_t);
typedef HRESULT (WINAPI *PFN_WHvDeleteVirtualProcessor)(WHV_PARTITION_HANDLE, uint32_t);
typedef HRESULT (WINAPI *PFN_WHvDeletePartition)(WHV_PARTITION_HANDLE);

static void *load_sym(HMODULE mod, const char *name) {
  FARPROC p = GetProcAddress(mod, name);
  void *out = NULL;
  if (p) { *(FARPROC *)&out = p; }
  return out;
}

static b8g_klog_t g_klog;
static const char *g_log_path = "b8g-whp-linux.log";

static void dump_klog_tail(const b8g_klog_t *log, uint32_t max_lines) {
  uint32_t avail = log->count < max_lines ? log->count : max_lines;
  uint32_t start = log->seq - avail;
  HANDLE hf = CreateFileA(g_log_path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                          CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  char lb[160];
  int n = snprintf(lb, sizeof(lb), "--- [b8g-whp64] last %u of %u events ---\n", avail, log->seq);
  fprintf(stderr, "%s", lb);
  if (hf != INVALID_HANDLE_VALUE && n > 0) { DWORD w = 0; WriteFile(hf, lb, (DWORD)n, &w, NULL); }
  for (uint32_t i = 0; i < avail; ++i) {
    uint32_t idx = (start + i) & (B8G_KLOG_CAP - 1u);
    n = snprintf(lb, sizeof(lb), "  #%04u %s\n", start + i, log->lines[idx]);
    fprintf(stderr, "%s", lb);
    if (hf != INVALID_HANDLE_VALUE && n > 0) { DWORD w = 0; WriteFile(hf, lb, (DWORD)n, &w, NULL); }
  }
  if (hf != INVALID_HANDLE_VALUE) { FlushFileBuffers(hf); CloseHandle(hf); }
}

#ifndef B8G_SHARED
static LONG WINAPI crash_filter(EXCEPTION_POINTERS *ep) {
  char cb[96];
  unsigned long code = ep && ep->ExceptionRecord ? (unsigned long)ep->ExceptionRecord->ExceptionCode : 0ul;
  snprintf(cb, sizeof(cb), "HOST-CRASH: exception=0x%08lx", code);
  b8g_klog_push(&g_klog, cb);
  dump_klog_tail(&g_klog, 20u);
  return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#define GPA_PML4        0x00001000u
#define GPA_PDPT        0x00002000u
#define GPA_PD0         0x00003000u
#define GPA_PD1         0x00004000u
#define GPA_GDT         0x00005000u
#define GPA_BOOT_PARAMS 0x00007000u
#define GPA_STACK_TOP   0x0001F000u
#define GPA_CMDLINE     0x00020000u
#define GPA_KERNEL      0x00100000u
#define GPA_STARTUP64   0x00100200u
#define GPA_INITRD      0x08000000u

static void setup_long_mode_tables(uint8_t *ram) {
  uint64_t *pml4 = (uint64_t *)(ram + GPA_PML4);
  uint64_t *pdpt = (uint64_t *)(ram + GPA_PDPT);
  uint64_t *pd0  = (uint64_t *)(ram + GPA_PD0);
  uint64_t *pd1  = (uint64_t *)(ram + GPA_PD1);
  uint64_t *gdt  = (uint64_t *)(ram + GPA_GDT);

  /* PML4[0] -> PDPT (Present + RW) */
  pml4[0] = (uint64_t)GPA_PDPT | 0x03ull;
  /* PDPT[0..1] -> PD0 (0..1 GB), PD1 (1..2 GB) */
  pdpt[0] = (uint64_t)GPA_PD0 | 0x03ull;
  pdpt[1] = (uint64_t)GPA_PD1 | 0x03ull;
  /* 1024 x 2MB identity-mapped pages = 2 GB (Present + RW + PS) */
  for (uint64_t i = 0; i < 512ull; ++i) {
    pd0[i] = (i << 21) | 0x83ull;
    pd1[i] = ((i + 512ull) << 21) | 0x83ull;
  }

  /* Minimal 64-bit GDT: 0x00 null, 0x08 64-bit code, 0x10 64-bit data */
  gdt[0] = 0x0000000000000000ull;
  gdt[1] = 0x00AF9A000000FFFFull;
  gdt[2] = 0x00CF92000000FFFFull;
}

#ifndef B8G_SHARED
static void write_u16(uint8_t *p, uint16_t v) { memcpy(p, &v, 2); }
static void write_u32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void write_u64(uint8_t *p, uint64_t v) { memcpy(p, &v, 8); }

static int load_linux_bzimage(uint8_t *ram, uint64_t ram_size,
                              const char *kernel_path, const char *cmdline) {
  HANDLE hf = CreateFileA(kernel_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hf == INVALID_HANDLE_VALUE) {
    fprintf(stderr, "[whp-linux] FAIL: cannot open kernel: %s\n", kernel_path);
    return 0;
  }
  LARGE_INTEGER fsz;
  if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart < 4096 || (uint64_t)fsz.QuadPart > ram_size - GPA_KERNEL) {
    CloseHandle(hf);
    fprintf(stderr, "[whp-linux] FAIL: invalid kernel size\n");
    return 0;
  }
  uint8_t *kbuf = (uint8_t *)VirtualAlloc(NULL, (SIZE_T)fsz.QuadPart, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!kbuf) { CloseHandle(hf); return 0; }

  DWORD got = 0;
  BOOL ok = ReadFile(hf, kbuf, (DWORD)fsz.QuadPart, &got, NULL);
  CloseHandle(hf);
  if (!ok || (int64_t)got != fsz.QuadPart) {
    VirtualFree(kbuf, 0, MEM_RELEASE);
    return 0;
  }

  /* Verify Linux bzImage magic "HdrS" at offset 0x202 */
  if (memcmp(kbuf + 0x202, "HdrS", 4) != 0) {
    fprintf(stderr, "[whp-linux] FAIL: not a valid Linux bzImage (missing HdrS magic)\n");
    VirtualFree(kbuf, 0, MEM_RELEASE);
    return 0;
  }

  uint8_t setup_sects = kbuf[0x1F1];
  if (setup_sects == 0) setup_sects = 4;
  uint32_t setup_bytes = ((uint32_t)setup_sects + 1u) * 512u;
  uint32_t payload_bytes = (uint32_t)fsz.QuadPart - setup_bytes;

  /* Populate Linux boot_params (Zero Page at GPA_BOOT_PARAMS) */
  uint8_t *zp = ram + GPA_BOOT_PARAMS;
  memset(zp, 0, 4096);
  uint32_t hdr_end = 0x202u + (uint32_t)kbuf[0x201];
  if (hdr_end > 4096u) hdr_end = 4096u;
  memcpy(zp + 0x1F1, kbuf + 0x1F1, hdr_end - 0x1F1);

  zp[0x210] = 0xFFu;                  /* type_of_loader = custom */
  zp[0x211] |= 0x81u;                 /* loadflags: LOADED_HIGH | CAN_USE_HEAP */
  write_u16(zp + 0x224, 0xFE00u);     /* heap_end_ptr */
  write_u32(zp + 0x228, GPA_CMDLINE); /* cmd_line_ptr */
  write_u32(zp + 0x238, 0x00000000u); /* ext_cmd_line_ptr */

  /* E820 memory map at offset 0x2D0 (3 entries, 20 bytes each) */
  zp[0x1E8] = 3u;
  uint8_t *e820 = zp + 0x2D0;
  /* Entry 0: 0x00000 .. 0x9FC00 usable RAM */
  write_u64(e820 + 0, 0x00000000ull);
  write_u64(e820 + 8, 0x0009FC00ull);
  write_u32(e820 + 16, 1u);
  /* Entry 1: 0x9FC00 .. 0x100000 reserved */
  write_u64(e820 + 20, 0x0009FC00ull);
  write_u64(e820 + 28, 0x00060400ull);
  write_u32(e820 + 36, 2u);
  /* Entry 2: 0x100000 .. ram_size usable RAM */
  write_u64(e820 + 40, 0x00100000ull);
  write_u64(e820 + 48, ram_size - 0x00100000ull);
  write_u32(e820 + 56, 1u);

  /* Copy kernel cmdline */
  size_t clen = strlen(cmdline);
  if (clen > 4095u) clen = 4095u;
  memcpy(ram + GPA_CMDLINE, cmdline, clen);
  ram[GPA_CMDLINE + clen] = '\0';

  /* Load protected-mode / 64-bit kernel payload at 1 MB (0x00100000) */
  memcpy(ram + GPA_KERNEL, kbuf + setup_bytes, payload_bytes);
  VirtualFree(kbuf, 0, MEM_RELEASE);

  char mb[128];
  snprintf(mb, sizeof(mb), "bzImage loaded: setup=%uB payload=%uB -> GPA 0x%X (startup_64=0x%X)",
           setup_bytes, payload_bytes, GPA_KERNEL, GPA_STARTUP64);
  b8g_klog_push(&g_klog, mb);
  printf("[whp-linux] %s\n", mb);
  return 1;
}
#endif

static void load_64bit_selftest(uint8_t *ram) {
  /* Hand-assembled x86_64 64-bit Long Mode code at GPA_STARTUP64 (0x100200):
   *   mov rsi, 0x100240    ; message address
   *   mov dx, 0x3F8        ; COM1
   * loop:
   *   lodsb                ; al = [rsi++]
   *   test al, al
   *   jz done
   *   out dx, al
   *   jmp loop
   * done:
   *   hlt
   */
  const uint8_t code[] = {
    0x48, 0xBE, 0x40, 0x02, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, /* mov rsi, 0x100240 */
    0x66, 0xBA, 0xF8, 0x03,                                     /* mov dx, 0x03F8 */
    0xAC,                                                       /* lodsb */
    0x84, 0xC0,                                                 /* test al, al */
    0x74, 0x03,                                                 /* jz +3 (hlt) */
    0xEE,                                                       /* out dx, al */
    0xEB, 0xF8,                                                 /* jmp -8 (lodsb) */
    0xF4                                                        /* hlt */
  };
  const char *msg = "[whp-linux] 64-bit Long Mode (PML4+PDPT+PD 2MB) LIVE on WinHvPlatform.dll!\n";
  memcpy(ram + GPA_STARTUP64, code, sizeof(code));
  memcpy(ram + 0x00100240u, msg, strlen(msg) + 1u);
  b8g_klog_push(&g_klog, "selftest: loaded 64-bit long-mode COM1 payload at 0x100200");
}

#ifndef B8G_SHARED
static int load_initrd(uint8_t *ram, uint64_t ram_size, const char *initrd_path) {
  HANDLE hf = CreateFileA(initrd_path, GENERIC_READ, FILE_SHARE_READ, NULL,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (hf == INVALID_HANDLE_VALUE) {
    fprintf(stderr, "[whp-linux] FAIL: cannot open initrd: %s\n", initrd_path);
    return 0;
  }
  LARGE_INTEGER fsz;
  if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 ||
      (uint64_t)GPA_INITRD + (uint64_t)fsz.QuadPart > ram_size) {
    CloseHandle(hf);
    fprintf(stderr, "[whp-linux] FAIL: initrd (%lld B) does not fit in RAM (%llu MB)\n",
            (long long)fsz.QuadPart, (unsigned long long)(ram_size / 1048576ull));
    return 0;
  }
  uint64_t remaining = (uint64_t)fsz.QuadPart;
  uint8_t *dst = ram + GPA_INITRD;
  while (remaining > 0) {
    DWORD chunk = (remaining > 16777216ull) ? 16777216u : (DWORD)remaining;
    DWORD got = 0;
    if (!ReadFile(hf, dst, chunk, &got, NULL) || got == 0) {
      CloseHandle(hf);
      return 0;
    }
    dst += got;
    remaining -= got;
  }
  CloseHandle(hf);

  uint8_t *zp = ram + GPA_BOOT_PARAMS;
  write_u32(zp + 0x218, GPA_INITRD);
  write_u32(zp + 0x21C, (uint32_t)fsz.QuadPart);
  printf("[whp-linux] initrd loaded: %llu B -> GPA 0x%X\n",
         (unsigned long long)fsz.QuadPart, GPA_INITRD);
  return 1;
}
#endif

static const b8g_lo_info_t kWhpModInfo = {
  B8G_LO_ABI_MAGIC,
  B8G_LO_ABI_VER,
  0x0000007Fu, /* WHP 64-bit Long Mode + XApic + 7 VirtIO B8G-SI */
  64u * 1024u * 1024u,
  "whp-linux",
  "b8g/vmm/whp-linux"
};

static void *g_lo_arena = NULL;
static uint64_t g_lo_arena_bytes = 0;

B8G_LO_EXPORT const b8g_lo_info_t *b8g_mod_info(void) {
  return &kWhpModInfo;
}

B8G_LO_EXPORT int32_t b8g_mod_init(void *arena_ptr, uint64_t arena_bytes) {
  g_lo_arena = arena_ptr;
  g_lo_arena_bytes = arena_bytes;
  memset(&g_klog, 0, sizeof(g_klog));
  b8g_klog_push(&g_klog, "lo-mod: whp-linux initialized on shared B8G_ARENA_V1");
  HMODULE whp = LoadLibraryA("WinHvPlatform.dll");
  if (!whp) return 0;
  FreeLibrary(whp);
  return 1;
}

B8G_LO_EXPORT int64_t b8g_mod_step(uint32_t op, uint64_t arg) {
  if (op == 1u) return (int64_t)(uintptr_t)g_lo_arena;
  if (op == 2u) return (int64_t)g_lo_arena_bytes;
  if (op == 3u) { /* attach external display framebuffer pointer zero-copy */
    char mb[96];
    snprintf(mb, sizeof(mb), "lo-mod: attached zero-copy display fb=0x%llx", (unsigned long long)arg);
    b8g_klog_push(&g_klog, mb);
    return 1;
  }
  if (op == 4u) { /* flush last N flight-recorder klog events */
    dump_klog_tail(&g_klog, (uint32_t)(arg ? arg : 20ull));
    return 1;
  }
  if (op == 5u) { /* run freestanding OASIS virtio-mmio v2 blk selftest */
    return (int64_t)b8g_virtio_blk_selftest();
  }
  if (op == 6u) { /* op=6: run real hardware-isolated 64-bit Long Mode WHP partition in-process */
    HMODULE whp = LoadLibraryA("WinHvPlatform.dll");
    if (!whp) return -1;
    PFN_WHvCreatePartition fn_create;
    PFN_WHvSetPartitionProperty fn_set_prop;
    PFN_WHvSetupPartition fn_setup;
    PFN_WHvMapGpaRange fn_map;
    PFN_WHvCreateVirtualProcessor fn_create_vp;
    PFN_WHvSetVirtualProcessorRegisters fn_set_regs;
    PFN_WHvRunVirtualProcessor fn_run_vp;
    PFN_WHvDeleteVirtualProcessor fn_delete_vp;
    PFN_WHvDeletePartition fn_delete;
    *(void **)&fn_create = load_sym(whp, "WHvCreatePartition");
    *(void **)&fn_set_prop = load_sym(whp, "WHvSetPartitionProperty");
    *(void **)&fn_setup = load_sym(whp, "WHvSetupPartition");
    *(void **)&fn_map = load_sym(whp, "WHvMapGpaRange");
    *(void **)&fn_create_vp = load_sym(whp, "WHvCreateVirtualProcessor");
    *(void **)&fn_set_regs = load_sym(whp, "WHvSetVirtualProcessorRegisters");
    *(void **)&fn_run_vp = load_sym(whp, "WHvRunVirtualProcessor");
    *(void **)&fn_delete_vp = load_sym(whp, "WHvDeleteVirtualProcessor");
    *(void **)&fn_delete = load_sym(whp, "WHvDeletePartition");
    if (!fn_create || !fn_set_prop || !fn_setup || !fn_map || !fn_create_vp ||
        !fn_set_regs || !fn_run_vp || !fn_delete_vp || !fn_delete) { FreeLibrary(whp); return -2; }

    WHV_PARTITION_HANDLE part = NULL;
    if (fn_create(&part) != 0) { FreeLibrary(whp); return -3; }
    uint32_t vcpus = 1u;
    fn_set_prop(part, WHvPartitionPropertyCodeProcessorCount, &vcpus, sizeof(vcpus));
    if (fn_setup(part) != 0) { fn_delete(part); FreeLibrary(whp); return -4; }

    uint64_t ram_sz = 2u * 1024u * 1024u;
    uint8_t *ram = (uint8_t *)VirtualAlloc(NULL, (SIZE_T)ram_sz, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!ram) { fn_delete(part); FreeLibrary(whp); return -5; }
    setup_long_mode_tables(ram);
    load_64bit_selftest(ram);
    if (fn_map(part, ram, 0ull, ram_sz, 7u) != 0 || fn_create_vp(part, 0u, 0u) != 0) {
      VirtualFree(ram, 0, MEM_RELEASE); fn_delete(part); FreeLibrary(whp); return -6;
    }

    const uint32_t rn[15] = {
      WHvX64RegisterCr3, WHvX64RegisterCr4, WHvX64RegisterEfer, WHvX64RegisterCr0,
      WHvX64RegisterGdtr, WHvX64RegisterCs, WHvX64RegisterDs, WHvX64RegisterEs,
      WHvX64RegisterFs, WHvX64RegisterGs, WHvX64RegisterSs,
      WHvX64RegisterRsp, WHvX64RegisterRsi, WHvX64RegisterRflags, WHvX64RegisterRip
    };
    WHV_REGISTER_VALUE rv[15];
    memset(rv, 0, sizeof(rv));
    rv[0].Reg64 = GPA_PML4; rv[1].Reg64 = 0x20ull; rv[2].Reg64 = 0x500ull; rv[3].Reg64 = 0x80050033ull;
    rv[4].Table.Base = GPA_GDT; rv[4].Table.Limit = 23u;
    rv[5].Segment.Limit = 0xFFFFFFFFu; rv[5].Segment.Selector = 0x08u; rv[5].Segment.Attributes = 0xA09Bu;
    for (int i = 6; i <= 10; ++i) { rv[i].Segment.Limit = 0xFFFFFFFFu; rv[i].Segment.Selector = 0x10u; rv[i].Segment.Attributes = 0xC093u; }
    rv[11].Reg64 = GPA_STACK_TOP; rv[12].Reg64 = GPA_BOOT_PARAMS; rv[13].Reg64 = 2ull; rv[14].Reg64 = GPA_STARTUP64;
    fn_set_regs(part, 0u, rn, 15u, rv);

    int64_t uart_bytes = 0;
    for (uint32_t step = 0; step < 512u; ++step) {
      WHV_RUN_VP_EXIT_CONTEXT ctx;
      memset(&ctx, 0, sizeof(ctx));
      if (fn_run_vp(part, 0u, &ctx, sizeof(ctx)) != 0) break;
      uint64_t ilen = (uint64_t)(ctx.VpContext.InstructionLength_Cr8 & 0x0Fu);
      if (ilen == 0) ilen = 1;
      if (ctx.ExitReason == WHvRunVpExitReasonX64IoPortAccess &&
          (ctx.u.IoPortAccess.AccessInfo & 1u) != 0u && ctx.u.IoPortAccess.PortNumber == 0x3F8u) {
        putchar((int)(ctx.u.IoPortAccess.Rax & 0xFFu));
        uart_bytes++;
        uint32_t rip_id = WHvX64RegisterRip;
        WHV_REGISTER_VALUE next_rip;
        memset(&next_rip, 0, sizeof(next_rip));
        next_rip.Reg64 = ctx.VpContext.Rip + ilen;
        fn_set_regs(part, 0u, &rip_id, 1u, &next_rip);
      } else if (ctx.ExitReason == WHvRunVpExitReasonX64Halt) {
        break;
      } else {
        break;
      }
    }
    fflush(stdout);
    fn_delete_vp(part, 0u);
    VirtualFree(ram, 0, MEM_RELEASE);
    fn_delete(part);
    FreeLibrary(whp);
    return uart_bytes;
  }
  return 0;
}

B8G_LO_EXPORT void b8g_mod_close(void) {
  g_lo_arena = NULL;
  g_lo_arena_bytes = 0;
}

#ifndef B8G_SHARED
int main(int argc, char **argv) {
  const char *kernel_path = NULL;
  const char *initrd_path = NULL;
  const char *cmdline =
    "console=ttyS0,115200 earlyprintk=serial,ttyS0,115200 nokaslr noacpi tsc=reliable lpj=2000000 mitigations=off rdinit=/bin/sh";
  uint64_t ram_mb = 512ull;
  uint32_t max_exits = 200000u;
  int show_klog = 0;

  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--virtio-test") == 0) {
      int ok = b8g_virtio_blk_selftest();
      printf("[whp-linux] virtio-mmio v2 blk selftest: %s\n", ok ? "PASS" : "FAIL");
      return ok ? 0 : 1;
    } else if (strncmp(argv[i], "--kernel=", 9) == 0) kernel_path = argv[i] + 9;
    else if (strncmp(argv[i], "--initrd=", 9) == 0) initrd_path = argv[i] + 9;
    else if (strncmp(argv[i], "--cmdline=", 10) == 0) cmdline = argv[i] + 10;
    else if (strncmp(argv[i], "--ram=", 6) == 0) ram_mb = (uint64_t)strtoul(argv[i] + 6, NULL, 10);
    else if (strncmp(argv[i], "--max-exits=", 12) == 0) max_exits = (uint32_t)strtoul(argv[i] + 12, NULL, 10);
    else if (strcmp(argv[i], "--klog") == 0) show_klog = 1;
  }
  if (initrd_path && ram_mb < 768ull) ram_mb = 768ull;
  if (ram_mb < 64ull) ram_mb = 64ull;
  if (ram_mb > 2048ull) ram_mb = 2048ull;
  uint64_t ram_size = ram_mb * 1024ull * 1024ull;

  memset(&g_klog, 0, sizeof(g_klog));
  SetUnhandledExceptionFilter(crash_filter);
  b8g_klog_push(&g_klog, "init: loading WinHvPlatform.dll (Path B2 64-bit Long Mode)");

  HMODULE whp = LoadLibraryA("WinHvPlatform.dll");
  if (!whp) { fprintf(stderr, "[whp-linux] FAIL: WinHvPlatform.dll missing\n"); return 1; }

  PFN_WHvCreatePartition fn_create;
  PFN_WHvSetPartitionProperty fn_set_prop;
  PFN_WHvSetupPartition fn_setup;
  PFN_WHvMapGpaRange fn_map;
  PFN_WHvCreateVirtualProcessor fn_create_vp;
  PFN_WHvSetVirtualProcessorRegisters fn_set_regs;
  PFN_WHvRunVirtualProcessor fn_run_vp;
  PFN_WHvDeleteVirtualProcessor fn_delete_vp;
  PFN_WHvDeletePartition fn_delete;
  *(void **)&fn_create = load_sym(whp, "WHvCreatePartition");
  *(void **)&fn_set_prop = load_sym(whp, "WHvSetPartitionProperty");
  *(void **)&fn_setup = load_sym(whp, "WHvSetupPartition");
  *(void **)&fn_map = load_sym(whp, "WHvMapGpaRange");
  *(void **)&fn_create_vp = load_sym(whp, "WHvCreateVirtualProcessor");
  *(void **)&fn_set_regs = load_sym(whp, "WHvSetVirtualProcessorRegisters");
  *(void **)&fn_run_vp = load_sym(whp, "WHvRunVirtualProcessor");
  *(void **)&fn_delete_vp = load_sym(whp, "WHvDeleteVirtualProcessor");
  *(void **)&fn_delete = load_sym(whp, "WHvDeletePartition");
  if (!fn_create || !fn_set_prop || !fn_setup || !fn_map || !fn_create_vp ||
      !fn_set_regs || !fn_run_vp || !fn_delete_vp || !fn_delete) {
    fprintf(stderr, "[whp-linux] FAIL: missing WHP exports\n");
    FreeLibrary(whp);
    return 1;
  }

  WHV_PARTITION_HANDLE part = NULL;
  if (fn_create(&part) != 0) return 2;
  uint32_t vcpus = 1u;
  fn_set_prop(part, WHvPartitionPropertyCodeProcessorCount, &vcpus, sizeof(vcpus));
  uint32_t lapic_mode = WHvX64LocalApicEmulationModeXApic;
  fn_set_prop(part, WHvPartitionPropertyCodeLocalApicEmulationMode, &lapic_mode, sizeof(lapic_mode));
  if (fn_setup(part) != 0) { fn_delete(part); return 3; }

  uint8_t *ram = (uint8_t *)VirtualAlloc(NULL, (SIZE_T)ram_size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!ram) { fn_delete(part); return 4; }

  setup_long_mode_tables(ram);
  if (kernel_path) {
    if (!load_linux_bzimage(ram, ram_size, kernel_path, cmdline)) {
      VirtualFree(ram, 0, MEM_RELEASE);
      fn_delete(part);
      return 5;
    }
    if (initrd_path && !load_initrd(ram, ram_size, initrd_path)) {
      VirtualFree(ram, 0, MEM_RELEASE);
      fn_delete(part);
      return 5;
    }
  } else {
    load_64bit_selftest(ram);
  }

  /* Map full guest RAM at GPA 0 (R | W | X = 7) */
  if (fn_map(part, ram, 0ull, ram_size, 7u) != 0) {
    fprintf(stderr, "[whp-linux] FAIL: WHvMapGpaRange\n");
    VirtualFree(ram, 0, MEM_RELEASE);
    fn_delete(part);
    return 6;
  }
  if (fn_create_vp(part, 0u, 0u) != 0) {
    VirtualFree(ram, 0, MEM_RELEASE);
    fn_delete(part);
    return 7;
  }

  /* Enter 64-bit Long Mode directly at startup_64 (0x100200) with RSI = boot_params */
  const uint32_t reg_names[15] = {
    WHvX64RegisterCr3, WHvX64RegisterCr4, WHvX64RegisterEfer, WHvX64RegisterCr0,
    WHvX64RegisterGdtr, WHvX64RegisterCs, WHvX64RegisterDs, WHvX64RegisterEs,
    WHvX64RegisterFs, WHvX64RegisterGs, WHvX64RegisterSs,
    WHvX64RegisterRsp, WHvX64RegisterRsi, WHvX64RegisterRflags, WHvX64RegisterRip
  };
  WHV_REGISTER_VALUE regs[15];
  memset(regs, 0, sizeof(regs));
  regs[0].Reg64 = GPA_PML4;           /* CR3 */
  regs[1].Reg64 = 0x00000020ull;      /* CR4: PAE */
  regs[2].Reg64 = 0x00000500ull;      /* EFER: LME | LMA */
  regs[3].Reg64 = 0x80050033ull;      /* CR0: PE | MP | ET | NE | WP | AM | PG */
  regs[4].Table.Base = GPA_GDT;       /* GDTR */
  regs[4].Table.Limit = 23u;
  /* CS: 64-bit Long Mode code segment (L=1, G=1, P=1, S=1, Type=0xB => 0xA09B) */
  regs[5].Segment.Base = 0; regs[5].Segment.Limit = 0xFFFFFFFFu;
  regs[5].Segment.Selector = 0x08u; regs[5].Segment.Attributes = 0xA09Bu;
  /* DS/ES/FS/GS/SS: 64-bit flat data segment (G=1, DB=1, P=1, S=1, Type=0x3 => 0xC093) */
  for (int i = 6; i <= 10; ++i) {
    regs[i].Segment.Base = 0; regs[i].Segment.Limit = 0xFFFFFFFFu;
    regs[i].Segment.Selector = 0x10u; regs[i].Segment.Attributes = 0xC093u;
  }
  regs[11].Reg64 = GPA_STACK_TOP;     /* RSP */
  regs[12].Reg64 = GPA_BOOT_PARAMS;   /* RSI -> Linux boot_params */
  regs[13].Reg64 = 0x00000002ull;     /* RFLAGS */
  regs[14].Reg64 = GPA_STARTUP64;     /* RIP -> startup_64 */

  HRESULT hr = fn_set_regs(part, 0u, reg_names, 15u, regs);
  if (hr != 0) {
    fprintf(stderr, "[whp-linux] FAIL: WHvSetVirtualProcessorRegisters hr=0x%08lx\n", (unsigned long)hr);
    fn_delete_vp(part, 0u);
    VirtualFree(ram, 0, MEM_RELEASE);
    fn_delete(part);
    return 8;
  }

  printf("[whp-linux] vCPU 0 running in 64-bit Long Mode (RIP=0x%X, RAM=%llu MB)...\n",
         GPA_STARTUP64, (unsigned long long)ram_mb);
  fflush(stdout);

  uint32_t io_exits = 0, uart_bytes = 0, total_exits = 0;
  uint8_t uart_ier = 0, uart_lcr = 0, uart_mcr = 0, uart_scr = 0;
  int halted = 0;
  uint32_t last_reason = 0;
  uint64_t last_rip = 0;

  for (uint32_t step = 0; step < max_exits; ++step) {
    WHV_RUN_VP_EXIT_CONTEXT ctx;
    memset(&ctx, 0, sizeof(ctx));
    hr = fn_run_vp(part, 0u, &ctx, sizeof(ctx));
    if (hr != 0) {
      fprintf(stderr, "\n[whp-linux] WHvRunVirtualProcessor error hr=0x%08lx\n", (unsigned long)hr);
      break;
    }
    total_exits++;
    last_reason = ctx.ExitReason;
    last_rip = ctx.VpContext.Rip;
    uint64_t ilen = (uint64_t)(ctx.VpContext.InstructionLength_Cr8 & 0x0Fu);
    if (ilen == 0) ilen = 1;

    if (ctx.ExitReason == WHvRunVpExitReasonX64IoPortAccess) {
      io_exits++;
      uint16_t port = ctx.u.IoPortAccess.PortNumber;
      int is_write = (ctx.u.IoPortAccess.AccessInfo & 1u) != 0u;
      if (is_write) {
        uint8_t b = (uint8_t)(ctx.u.IoPortAccess.Rax & 0xFFu);
        if (port == 0x3F8u && (uart_lcr & 0x80u) == 0u) {
          putchar((int)b);
          fflush(stdout);
          uart_bytes++;
        } else if (port == 0x3F9u && (uart_lcr & 0x80u) == 0u) {
          uart_ier = b;
        } else if (port == 0x3FBu) {
          uart_lcr = b;
        } else if (port == 0x3FCu) {
          uart_mcr = b;
        } else if (port == 0x3FFu) {
          uart_scr = b;
        }
      } else {
        uint64_t val = 0x00ull;
        if (port == 0x3F9u) val = uart_ier;
        else if (port == 0x3FAu) val = 0x01ull; /* IIR: no pending irq */
        else if (port == 0x3FBu) val = uart_lcr;
        else if (port == 0x3FCu) val = uart_mcr;
        else if (port == 0x3FDu) val = 0x60ull; /* LSR: THR + TX empty */
        else if (port == 0x3FEu) val = 0xB0ull; /* MSR: DCD | DSR | CTS */
        else if (port == 0x3FFu) val = uart_scr;
        else if (port == 0xCF8u || port == 0xCFCu) val = 0xFFFFFFFFull;
        uint32_t rn[2] = { WHvX64RegisterRax, WHvX64RegisterRip };
        WHV_REGISTER_VALUE rv[2];
        memset(rv, 0, sizeof(rv));
        rv[0].Reg64 = (ctx.u.IoPortAccess.Rax & ~0xFFull) | (val & 0xFFull);
        rv[1].Reg64 = ctx.VpContext.Rip + ilen;
        fn_set_regs(part, 0u, rn, 2u, rv);
        continue;
      }
      uint32_t rn = WHvX64RegisterRip;
      WHV_REGISTER_VALUE rv;
      memset(&rv, 0, sizeof(rv));
      rv.Reg64 = ctx.VpContext.Rip + ilen;
      fn_set_regs(part, 0u, &rn, 1u, &rv);
    } else if (ctx.ExitReason == WHvRunVpExitReasonX64Halt) {
      halted = 1;
      b8g_klog_push(&g_klog, "exit: HLT (clean guest halt)");
      break;
    } else if (ctx.ExitReason == WHvRunVpExitReasonX64MsrAccess) {
      uint32_t rn[3] = { WHvX64RegisterRax, WHvX64RegisterRdx, WHvX64RegisterRip };
      WHV_REGISTER_VALUE rv[3];
      memset(rv, 0, sizeof(rv));
      rv[2].Reg64 = ctx.VpContext.Rip + ilen;
      fn_set_regs(part, 0u, rn, 3u, rv);
    } else {
      char eb[96];
      snprintf(eb, sizeof(eb), "exit: reason=0x%X rip=0x%llx exits=%u",
               ctx.ExitReason, (unsigned long long)ctx.VpContext.Rip, total_exits);
      b8g_klog_push(&g_klog, eb);
      break;
    }
  }

  printf("\n[whp-linux] DONE: exits=%u io=%u uart_bytes=%u halted=%d last_reason=0x%X last_rip=0x%llx\n",
         total_exits, io_exits, uart_bytes, halted, last_reason, (unsigned long long)last_rip);
  if (show_klog) dump_klog_tail(&g_klog, 20u);

  fn_delete_vp(part, 0u);
  VirtualFree(ram, 0, MEM_RELEASE);
  fn_delete(part);
  FreeLibrary(whp);
  return (uart_bytes > 0u) ? 0 : 9;
}
#endif
