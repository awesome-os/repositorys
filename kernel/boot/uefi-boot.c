/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * kernel/boot/uefi-boot.c - Bare-Metal UEFI x86_64 Boot Adapter (`BOOTX64.EFI`).
 *
 * Pure freestanding C11 (0 libc, 0 GNU-EFI SDK, 0 Linux). Loads `\INIT.B8G`
 * from the EFI System Partition and delegates to shared `kernel/boot/b8g-boot.h`.
 */
#include "b8g-boot.h"

int _fltused = 0;

/* Minimal UEFI 2.x x86_64 ABI Definitions (0 external SDK headers) */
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

static void uefi_print_cb(void *ctx, const char *ascii) {
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *con = (EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *)ctx;
  CHAR16 buf[128];
  size_t i = 0;
  for (; ascii[i] && i + 1u < 128u; ++i) buf[i] = (CHAR16)(unsigned char)ascii[i];
  buf[i] = 0;
  con->OutputString(con, buf);
}

EFI_STATUS efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
  EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *con = SystemTable->ConOut;
  con->ClearScreen(con);

  EFI_GUID gLoadedImg = { 0x5B1B31A1u, 0x9562u, 0x11D2u, { 0x8Eu, 0x3Fu, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu } };
  EFI_GUID gSimpleFs  = { 0x0964E5B22u, 0x6459u, 0x11D2u, { 0x8Eu, 0x39u, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu } };
  EFI_LOADED_IMAGE_PROTOCOL *lip = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *sfs = NULL;
  EFI_FILE_PROTOCOL *root = NULL, *f = NULL;

  uint64_t vol_len = 0u;
  const uint8_t *vol_ptr = NULL;
  if (SystemTable->BootServices->HandleProtocol(ImageHandle, &gLoadedImg, (void **)&lip) == 0 &&
      SystemTable->BootServices->HandleProtocol(lip->DeviceHandle, &gSimpleFs, (void **)&sfs) == 0 &&
      sfs->OpenVolume(sfs, &root) == 0) {
    CHAR16 fname[10] = { 'I','N','I','T','.','B','8','G', 0 };
    if (root->Open(root, &f, fname, 1u, 0u) == 0) {
      vol_len = sizeof(g_b8g_vol_buf);
      if (f->Read(f, &vol_len, g_b8g_vol_buf) == 0) vol_ptr = g_b8g_vol_buf;
      f->Close(f);
    }
    root->Close(root);
  }

  (void)b8g_boot_run("Bare-Metal UEFI x86_64", "\r\n", uefi_print_cb, con,
                     vol_ptr, vol_len, "\\INIT.B8G");

  uefi_print_cb(con, "\r\nPress any key to exit...\r\n");
  uint64_t idx = 0;
  SystemTable->BootServices->WaitForEvent(1u, &SystemTable->ConIn->WaitForKey, &idx);
  EFI_INPUT_KEY key;
  SystemTable->ConIn->ReadKeyStroke(SystemTable->ConIn, &key);
  return 0;
}
