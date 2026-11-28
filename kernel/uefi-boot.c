/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * kernel/uefi-boot.c - Bare-Metal UEFI x86_64 Bootloader for AwesomeOs B8G.
 *
 * Pure freestanding C11 (0 libc, 0 GNU-EFI SDK, 0 Linux). Links directly with
 * `kernel/b8g-kernel.c` + `kernel/b8g-cpu.c`, loads `\INIT.B8G` (B8G Volume)
 * from the EFI System Partition, and runs `init -> readiness -> handleRequest`
 * directly on bare metal.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "b8g-isa.h"
#include "b8g-kernel.h"

/* Minimal freestanding Win64/UEFI runtime symbols for lld-link /nodefaultlib */
int _fltused = 0;

void *memset(void *dst, int c, size_t n) {
  volatile uint8_t *p = (volatile uint8_t *)dst;
  for (size_t i = 0; i < n; ++i) p[i] = (uint8_t)c;
  return dst;
}

void *memcpy(void *dst, const void *src, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  const uint8_t *s = (const uint8_t *)src;
  for (size_t i = 0; i < n; ++i) d[i] = s[i];
  return dst;
}

/* ---- Minimal UEFI 2.x x86_64 ABI Definitions (0 external SDK headers) ---- */
typedef uint64_t EFI_STATUS;
typedef void *EFI_HANDLE;
typedef void *EFI_EVENT;
typedef uint16_t CHAR16;

typedef struct { uint32_t Data1; uint16_t Data2, Data3; uint8_t Data4[8]; } EFI_GUID;
typedef struct { uint64_t Signature; uint32_t Revision, HeaderSize, CRC32, Reserved; } EFI_TABLE_HEADER;
typedef struct { uint16_t ScanCode; CHAR16 UnicodeChar; } EFI_INPUT_KEY;

typedef struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
  EFI_STATUS (*Reset)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, bool);
  EFI_STATUS (*OutputString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, CHAR16 *);
  void *TestString, *QueryMode, *SetMode, *SetAttribute;
  EFI_STATUS (*ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *);
};

typedef struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL EFI_SIMPLE_TEXT_INPUT_PROTOCOL;
struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
  EFI_STATUS (*Reset)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *, bool);
  EFI_STATUS (*ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *, EFI_INPUT_KEY *);
  EFI_EVENT WaitForKey;
};

typedef struct _EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;
struct _EFI_FILE_PROTOCOL {
  uint64_t Revision;
  EFI_STATUS (*Open)(EFI_FILE_PROTOCOL *, EFI_FILE_PROTOCOL **, CHAR16 *, uint64_t, uint64_t);
  EFI_STATUS (*Close)(EFI_FILE_PROTOCOL *);
  void *Delete;
  EFI_STATUS (*Read)(EFI_FILE_PROTOCOL *, uint64_t *, void *);
};

typedef struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;
struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
  uint64_t Revision;
  EFI_STATUS (*OpenVolume)(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *, EFI_FILE_PROTOCOL **);
};

typedef struct {
  uint32_t Revision;
  EFI_HANDLE ParentHandle;
  void *SystemTable;
  EFI_HANDLE DeviceHandle;
} EFI_LOADED_IMAGE_PROTOCOL;

typedef struct {
  EFI_TABLE_HEADER Hdr;
  void *RaiseTPL, *RestoreTPL;
  void *AllocatePages, *FreePages, *GetMemoryMap;
  EFI_STATUS (*AllocatePool)(uint32_t, uint64_t, void **);
  EFI_STATUS (*FreePool)(void *);
  void *CreateEvent, *SetTimer;
  EFI_STATUS (*WaitForEvent)(uint64_t, EFI_EVENT *, uint64_t *);
  void *SignalEvent, *CloseEvent, *CheckEvent;
  void *InstallProtocolInterface, *ReinstallProtocolInterface, *UninstallProtocolInterface;
  EFI_STATUS (*HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **);
} EFI_BOOT_SERVICES;

typedef struct {
  EFI_TABLE_HEADER Hdr;
  CHAR16 *FirmwareVendor;
  uint32_t FirmwareRevision;
  EFI_HANDLE ConsoleInHandle;
  EFI_SIMPLE_TEXT_INPUT_PROTOCOL *ConIn;
  EFI_HANDLE ConsoleOutHandle;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;
  EFI_HANDLE StandardErrorHandle;
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;
  void *RuntimeServices;
  EFI_BOOT_SERVICES *BootServices;
} EFI_SYSTEM_TABLE;

/* ---- B8G Volume (.b8g) Layout (matches compiler/holo-compiler/src/oci/oci-volume.h) ---- */
typedef struct {
  uint64_t magic, version, count, total_bytes, reserved[2];
} b8g_vol_hdr_t;

typedef struct {
  uint64_t key_hash64, blob_off, blob_len;
  char name[39];
  uint8_t kind;
} b8g_vol_entry_t;

static uint64_t uefi_fnv1a64(const char *s) {
  uint64_t h = 14695981039346656037ULL;
  for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
    h ^= (uint64_t)(*p);
    h *= 1099511628211ULL;
  }
  return h;
}

static void uefi_print(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *con, const char *ascii) {
  CHAR16 buf[128];
  size_t i = 0;
  for (; ascii[i] && i + 1u < 128u; ++i) buf[i] = (CHAR16)(unsigned char)ascii[i];
  buf[i] = 0;
  con->OutputString(con, buf);
}

static void uefi_print_u64(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *con, uint64_t v) {
  char tmp[32];
  size_t n = 0;
  if (v == 0u) tmp[n++] = '0';
  else {
    while (v > 0u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
  }
  CHAR16 out[32];
  for (size_t i = 0; i < n; ++i) out[i] = (CHAR16)tmp[n - 1u - i];
  out[n] = 0;
  con->OutputString(con, out);
}

static const b8g_vol_entry_t *vol_find(const uint8_t *vol, const char *fn_name) {
  const b8g_vol_hdr_t *h = (const b8g_vol_hdr_t *)vol;
  if (h->magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || h->version != 3u) return NULL;
  const b8g_vol_entry_t *entries = (const b8g_vol_entry_t *)(vol + sizeof(b8g_vol_hdr_t));
  uint64_t want = uefi_fnv1a64(fn_name);
  uint64_t lo = 0u, hi = h->count;
  while (lo < hi) {
    uint64_t mid = lo + ((hi - lo) >> 1);
    if (entries[mid].key_hash64 < want) lo = mid + 1u;
    else if (entries[mid].key_hash64 > want) hi = mid;
    else return &entries[mid];
  }
  return NULL;
}

static bool vol_run_fn(const uint8_t *vol, const char *fn_name,
                       uint64_t a0, uint64_t a1, uint64_t *out) {
  const b8g_vol_entry_t *e = vol_find(vol, fn_name);
  if (!e || e->blob_len == 0u) return false;
  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.r[1] = a0;
  cpu.r[2] = a1;
  const uint32_t *code = (const uint32_t *)(vol + e->blob_off);
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, code, (uint32_t)(e->blob_len / 4u), 4096u);
  if (trap != B8G_TRAP_HALTED) return false;
  if (out) *out = cpu.r[0];
  return true;
}

static b8g_kernel_t g_kernel;
static uint8_t g_vol_buf[65536];

EFI_STATUS efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *con = SystemTable->ConOut;
  con->ClearScreen(con);
  uefi_print(con, "======================================================\r\n");
  uefi_print(con, " AwesomeOs B8G Microkernel (Bare-Metal UEFI x86_64)\r\n");
  uefi_print(con, "======================================================\r\n");

  /* Initialize B8G microkernel on bare metal */
  b8g_kernel_init(&g_kernel, NULL);
  uefi_print(con, "[kernel] b8g-kernel initialized (0 Linux, 0 libc)\r\n");

  /* Load \INIT.B8G (B8G Volume) from EFI System Partition */
  EFI_GUID gLoadedImg = { 0x5B1B31A1u, 0x9562u, 0x11D2u, { 0x8Eu, 0x3Fu, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu } };
  EFI_GUID gSimpleFs  = { 0x0964E5B22u, 0x6459u, 0x11D2u, { 0x8Eu, 0x39u, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu } };
  EFI_LOADED_IMAGE_PROTOCOL *lip = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
  EFI_FILE_PROTOCOL *root = NULL, *f = NULL;

  if (SystemTable->BootServices->HandleProtocol(ImageHandle, &gLoadedImg, (void **)&lip) == 0 &&
      SystemTable->BootServices->HandleProtocol(lip->DeviceHandle, &gSimpleFs, (void **)&sfs) == 0 &&
      sfs->OpenVolume(sfs, &root) == 0) {
    CHAR16 fname[10] = { 'I','N','I','T','.','B','8','G', 0 };
    if (root->Open(root, &f, fname, 1u, 0u) == 0) {
      uint64_t sz = sizeof(g_vol_buf);
      if (f->Read(f, &sz, g_vol_buf) == 0) {
        f->Close(f);
        const b8g_vol_hdr_t *vh = (const b8g_vol_hdr_t *)g_vol_buf;
        uefi_print(con, "[boot]   loaded \\INIT.B8G (");
        uefi_print_u64(con, sz);
        uefi_print(con, " bytes, ");
        uefi_print_u64(con, vh->count);
        uefi_print(con, " fn blobs)\r\n");

        uint64_t r_init = 0, r_ready = 0, r_req = 0;
        if (vol_run_fn(g_vol_buf, "init", 0u, 0u, &r_init) &&
            vol_run_fn(g_vol_buf, "readiness", 0x23u, 0u, &r_ready) &&
            r_init != 0u && r_ready != 0u &&
            vol_run_fn(g_vol_buf, "handleRequest", 10u, 12u, &r_req)) {
          uefi_print(con, "[b8g]    init()                => "); uefi_print_u64(con, r_init); uefi_print(con, "\r\n");
          uefi_print(con, "[b8g]    readiness(0x23)       => "); uefi_print_u64(con, r_ready); uefi_print(con, "\r\n");
          uefi_print(con, "[b8g]    handleRequest(10, 12) => "); uefi_print_u64(con, r_req); uefi_print(con, "\r\n");
          (void)vol_run_fn(g_vol_buf, "preStop", 0u, 0u, NULL);
          (void)vol_run_fn(g_vol_buf, "dispose", 0u, 0u, NULL);
          uefi_print(con, "[ok]     AwesomeOs bare-metal B8G boot PASSED!\r\n");
        } else {
          uefi_print(con, "[fail]   B8G lifecycle execution failed\r\n");
        }
      }
    } else {
      uefi_print(con, "[fail]   could not open \\INIT.B8G\r\n");
    }
    root->Close(root);
  } else {
    uefi_print(con, "[fail]   UEFI SimpleFileSystem protocol unavailable\r\n");
  }

  uefi_print(con, "\r\nPress any key to exit...\r\n");
  uint64_t idx = 0;
  SystemTable->BootServices->WaitForEvent(1u, &SystemTable->ConIn->WaitForKey, &idx);
  EFI_INPUT_KEY key;
  SystemTable->ConIn->ReadKeyStroke(SystemTable->ConIn, &key);
  return 0;
}
