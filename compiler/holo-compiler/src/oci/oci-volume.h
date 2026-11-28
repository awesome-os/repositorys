/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci/oci-volume.h - Self-contained B8G Volume (`.b8g-vol`) packer &
 * zero-dependency El Torito UEFI ISO 9660 (`awesome-os.iso`) builder.
 */
#pragma once

#include "oci-build.h"

/* Single-slab B8G Volume layout (shared by bare-metal UEFI, mmap, and JS SAB) */
typedef struct {
  uint64_t magic;       /* B8G_VTABLE_MAGIC_V3 = 0x42384733 */
  uint64_t version;     /* 3 */
  uint64_t count;       /* number of sorted function entries */
  uint64_t total_bytes; /* total byte length of the volume */
  uint64_t reserved[2]; /* 48 bytes */
} b8g_slab_hdr_t;

typedef struct {
  uint64_t key_hash64;  /* FNV-1a 64-bit hash of function name */
  uint64_t blob_off;    /* 64-byte-aligned byte offset from start of volume */
  uint64_t blob_len;    /* byte length of raw b8g-b8g instructions */
  char     name[40];    /* NUL-terminated function name */
} b8g_slab_entry_t;     /* 64 bytes */

static size_t align64(size_t n) { return (n + 63u) & ~(size_t)63u; }

/* Pack a StealifyLang .mts module directly into a single flat init.b8g-vol */
static int cmd_pack_vol(const char *mts_path, const char *out_vol_path) {
  char *src = host_read_text_file(mts_path);
  if (!src) {
    fprintf(stderr, "holo-compiler pack-vol: failed to read %s\n", mts_path);
    return 1;
  }
  b8g_bin_export_t exports[B8G_BIN_MAX_EXPORTS];
  uint32_t export_count = 0;
  uint32_t code[B8G_BIN_MAX_INSNS];
  uint32_t code_len = 0;

  /* Use file-based parse so `import { ... } from 'constants.mts'` resolves cleanly */
  sl_ast_prog_t *prog = (sl_ast_prog_t *)calloc(1u, sizeof(sl_ast_prog_t));
  if (!prog) { free(src); return 1; }
  bool ok = sl_parse_mts_file(mts_path, prog) &&
            stealify_compile_prog_to_b8g(prog, exports, &export_count, code, &code_len);
  free(prog);
  free(src);
  if (!ok || export_count == 0u) {
    fprintf(stderr, "holo-compiler pack-vol: failed compiling %s\n", mts_path);
    return 1;
  }

  /* Slice each exported function into a position-independent b8g-b8g block */
  b8g_slab_entry_t entries[B8G_BIN_MAX_EXPORTS];
  uint32_t fn_words[B8G_BIN_MAX_EXPORTS][256];
  uint32_t fn_counts[B8G_BIN_MAX_EXPORTS];
  uint32_t n = 0;
  for (uint32_t i = 0; i < export_count && n < B8G_BIN_MAX_EXPORTS; ++i) {
    uint32_t base_pc = exports[i].pc, len = exports[i].insn_len;
    if (len == 0u || len > 256u) continue;
    for (uint32_t k = 0; k < len; ++k) {
      uint32_t w = code[base_pc + k];
      uint32_t op = (w >> 26) & 0x3Fu;
      if (op == B8G_OP_JMP || op == B8G_OP_BEQ || op == B8G_OP_BNE || op == B8G_OP_BLT) {
        uint32_t t = w & 0x3FFFu;
        if (t >= base_pc) t -= base_pc;
        w = (w & ~0x3FFFu) | (t & 0x3FFFu);
      }
      fn_words[n][k] = w;
    }
    memset(&entries[n], 0, sizeof(entries[n]));
    entries[n].key_hash64 = holo_fnv1a64(exports[i].name);
    entries[n].blob_len = (uint64_t)len * sizeof(uint32_t);
    snprintf(entries[n].name, sizeof(entries[n].name), "%s", exports[i].name);
    fn_counts[n] = len;
    n++;
  }

  /* Sort entries by key_hash64 (keep parallel fn_words/fn_counts in sync) */
  for (uint32_t i = 1u; i < n; ++i) {
    b8g_slab_entry_t ke = entries[i];
    uint32_t kc = fn_counts[i];
    uint32_t kw[256];
    memcpy(kw, fn_words[i], kc * sizeof(uint32_t));
    uint32_t j = i;
    while (j > 0u && ke.key_hash64 < entries[j - 1u].key_hash64) {
      entries[j] = entries[j - 1u];
      fn_counts[j] = fn_counts[j - 1u];
      memcpy(fn_words[j], fn_words[j - 1u], fn_counts[j - 1u] * sizeof(uint32_t));
      --j;
    }
    entries[j] = ke;
    fn_counts[j] = kc;
    memcpy(fn_words[j], kw, kc * sizeof(uint32_t));
  }

  size_t off = align64(sizeof(b8g_slab_hdr_t) + (size_t)n * sizeof(b8g_slab_entry_t));
  for (uint32_t i = 0; i < n; ++i) {
    entries[i].blob_off = (uint64_t)off;
    off += align64((size_t)entries[i].blob_len);
  }

  uint8_t *buf = (uint8_t *)calloc(1u, off);
  if (!buf) return 1;
  b8g_slab_hdr_t hdr = { (uint64_t)B8G_VTABLE_MAGIC_V3, 3u, (uint64_t)n, (uint64_t)off, { 0u, 0u } };
  memcpy(buf, &hdr, sizeof(hdr));
  memcpy(buf + sizeof(hdr), entries, (size_t)n * sizeof(b8g_slab_entry_t));
  for (uint32_t i = 0; i < n; ++i) {
    memcpy(buf + entries[i].blob_off, fn_words[i], (size_t)entries[i].blob_len);
  }

  bool wrote = oci_write_bytes(out_vol_path, buf, off);
  free(buf);
  if (!wrote) {
    fprintf(stderr, "holo-compiler pack-vol: failed writing %s\n", out_vol_path);
    return 1;
  }
  printf("[holo-compiler] packed B8G Volume -> %s (%u fn blobs, %llu bytes)\n",
         out_vol_path, (unsigned)n, (unsigned long long)off);
  return 0;
}

/* ---- Minimal FAT12 + El Torito UEFI ISO 9660 Builder (0 external tools) ---- */

static void fat12_set(uint8_t *fat, uint32_t clus, uint32_t val) {
  size_t pos = (size_t)clus + ((size_t)clus / 2u);
  if ((clus & 1u) == 0u) {
    fat[pos] = (uint8_t)(val & 0xFFu);
    fat[pos + 1u] = (uint8_t)((fat[pos + 1u] & 0xF0u) | ((val >> 8) & 0x0Fu));
  } else {
    fat[pos] = (uint8_t)((fat[pos] & 0x0Fu) | ((val << 4) & 0xF0u));
    fat[pos + 1u] = (uint8_t)((val >> 4) & 0xFFu);
  }
}

static void fat_dirent(uint8_t *slot, const char name11[11], uint8_t attr,
                       uint16_t start_clus, uint32_t size) {
  memset(slot, 0, 32u);
  memcpy(slot, name11, 11u);
  slot[11] = attr;
  slot[26] = (uint8_t)(start_clus & 0xFFu);
  slot[27] = (uint8_t)((start_clus >> 8) & 0xFFu);
  slot[28] = (uint8_t)(size & 0xFFu);
  slot[29] = (uint8_t)((size >> 8) & 0xFFu);
  slot[30] = (uint8_t)((size >> 16) & 0xFFu);
  slot[31] = (uint8_t)((size >> 24) & 0xFFu);
}

static void iso_both16(uint8_t *p, uint16_t v) {
  p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 8);    p[3] = (uint8_t)(v & 0xFFu);
}

static void iso_both32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v & 0xFFu); p[1] = (uint8_t)((v >> 8) & 0xFFu);
  p[2] = (uint8_t)((v >> 16) & 0xFFu); p[3] = (uint8_t)((v >> 24) & 0xFFu);
  p[4] = p[3]; p[5] = p[2]; p[6] = p[1]; p[7] = p[0];
}

static uint8_t *read_bin_all(const char *path, size_t *out_len) {
  long sz = oci_file_size(path);
  if (sz <= 0 || sz > 1024 * 1024) return NULL;
  uint8_t *b = (uint8_t *)malloc((size_t)sz);
  if (!b) return NULL;
  FILE *f = fopen(path, "rb");
  if (!f || fread(b, 1u, (size_t)sz, f) != (size_t)sz) {
    if (f) fclose(f);
    free(b);
    return NULL;
  }
  fclose(f);
  *out_len = (size_t)sz;
  return b;
}

static int cmd_pack_iso(const char *efi_path, const char *vol_path, const char *iso_path) {
  size_t efi_len = 0, vol_len = 0;
  uint8_t *efi = read_bin_all(efi_path, &efi_len);
  uint8_t *vol = read_bin_all(vol_path, &vol_len);
  if (!efi || !vol) {
    free(efi); free(vol);
    fprintf(stderr, "holo-compiler pack-iso: failed to read %s or %s\n", efi_path, vol_path);
    return 1;
  }

  /* 1. Build 1.44 MB FAT12 EFI System Partition (2880 x 512 B sectors) */
  enum { ESP_SECS = 2880, SEC_SZ = 512, ESP_BYTES = ESP_SECS * SEC_SZ, DATA_LBA = 33 };
  uint8_t *esp = (uint8_t *)calloc(1u, ESP_BYTES);
  if (!esp) { free(efi); free(vol); return 1; }

  /* FAT12 BPB (sector 0) */
  esp[0] = 0xEBu; esp[1] = 0x3Cu; esp[2] = 0x90u;
  memcpy(esp + 3, "AWESOME ", 8u);
  esp[11] = 0x00u; esp[12] = 0x02u; /* 512 B/sector */
  esp[13] = 1u;                     /* 1 sector/cluster */
  esp[14] = 1u; esp[15] = 0u;       /* 1 reserved sector */
  esp[16] = 2u;                     /* 2 FATs */
  esp[17] = 224u; esp[18] = 0u;     /* 224 root dir entries (14 sectors) */
  esp[19] = (uint8_t)(ESP_SECS & 0xFFu); esp[20] = (uint8_t)(ESP_SECS >> 8);
  esp[21] = 0xF0u;                  /* media descriptor */
  esp[22] = 9u; esp[23] = 0u;       /* 9 sectors/FAT */
  esp[24] = 18u; esp[26] = 2u;      /* geometry */
  esp[38] = 0x29u;
  memcpy(esp + 43, "AWESOME_OS ", 11u);
  memcpy(esp + 54, "FAT12   ", 8u);
  esp[510] = 0x55u; esp[511] = 0xAAu;

  uint8_t *fat1 = esp + SEC_SZ;
  fat1[0] = 0xF0u; fat1[1] = 0xFFu; fat1[2] = 0xFFu;
  fat12_set(fat1, 2u, 0xFFFu); /* cluster 2 = /EFI */
  fat12_set(fat1, 3u, 0xFFFu); /* cluster 3 = /EFI/BOOT */

  uint32_t efi_clus = 4u;
  uint32_t efi_secs = (uint32_t)((efi_len + SEC_SZ - 1u) / SEC_SZ);
  for (uint32_t i = 0; i < efi_secs; ++i) {
    fat12_set(fat1, efi_clus + i, (i + 1u < efi_secs) ? (efi_clus + i + 1u) : 0xFFFu);
  }
  uint32_t vol_clus = efi_clus + efi_secs;
  uint32_t vol_secs = (uint32_t)((vol_len + SEC_SZ - 1u) / SEC_SZ);
  for (uint32_t i = 0; i < vol_secs; ++i) {
    fat12_set(fat1, vol_clus + i, (i + 1u < vol_secs) ? (vol_clus + i + 1u) : 0xFFFu);
  }
  memcpy(esp + 10u * SEC_SZ, fat1, 9u * SEC_SZ); /* FAT2 mirror */

  /* Root dir (sector 19): EFI/ and INIT.B8G */
  uint8_t *root_dir = esp + 19u * SEC_SZ;
  fat_dirent(root_dir + 0u,  "EFI        ", 0x10u, 2u, 0u);
  fat_dirent(root_dir + 32u, "INIT    B8G", 0x20u, (uint16_t)vol_clus, (uint32_t)vol_len);

  /* /EFI (cluster 2 -> sector 33) */
  uint8_t *efi_dir = esp + (DATA_LBA + 0u) * SEC_SZ;
  fat_dirent(efi_dir + 0u,  ".          ", 0x10u, 2u, 0u);
  fat_dirent(efi_dir + 32u, "..         ", 0x10u, 0u, 0u);
  fat_dirent(efi_dir + 64u, "BOOT       ", 0x10u, 3u, 0u);

  /* /EFI/BOOT (cluster 3 -> sector 34) */
  uint8_t *boot_dir = esp + (DATA_LBA + 1u) * SEC_SZ;
  fat_dirent(boot_dir + 0u,  ".          ", 0x10u, 3u, 0u);
  fat_dirent(boot_dir + 32u, "..         ", 0x10u, 2u, 0u);
  fat_dirent(boot_dir + 64u, "BOOTX64 EFI", 0x20u, (uint16_t)efi_clus, (uint32_t)efi_len);

  /* File payloads */
  memcpy(esp + (DATA_LBA + (efi_clus - 2u)) * SEC_SZ, efi, efi_len);
  memcpy(esp + (DATA_LBA + (vol_clus - 2u)) * SEC_SZ, vol, vol_len);
  free(efi); free(vol);

  /* 2. Wrap ESP in El Torito UEFI ISO 9660 image */
  enum { ISO_SEC = 2048, ESP_ISO_SECS = ESP_BYTES / ISO_SEC, TOTAL_ISO_SECS = 21 + ESP_ISO_SECS };
  uint8_t *iso = (uint8_t *)calloc(TOTAL_ISO_SECS, ISO_SEC);
  if (!iso) { free(esp); return 1; }

  /* Sector 16: Primary Volume Descriptor */
  uint8_t *pvd = iso + 16u * ISO_SEC;
  pvd[0] = 1u; memcpy(pvd + 1, "CD001", 5u); pvd[6] = 1u;
  memset(pvd + 8, ' ', 64u);
  memcpy(pvd + 8, "AWESOME_OS", 10u);
  memcpy(pvd + 40, "AWESOME_OS_UEFI", 15u);
  iso_both32(pvd + 80, TOTAL_ISO_SECS);
  iso_both16(pvd + 120, 1u); iso_both16(pvd + 124, 1u); iso_both16(pvd + 128, ISO_SEC);
  /* Root directory record inside PVD (offset 156, 34 bytes) */
  uint8_t *rr = pvd + 156;
  rr[0] = 34u; iso_both32(rr + 2, 19u); iso_both32(rr + 10, ISO_SEC);
  rr[25] = 0x02u; iso_both16(rr + 28, 1u); rr[32] = 1u; rr[33] = 0u;

  /* Sector 17: El Torito Boot Record Volume Descriptor */
  uint8_t *br = iso + 17u * ISO_SEC;
  br[0] = 0u; memcpy(br + 1, "CD001", 5u); br[6] = 1u;
  memcpy(br + 7, "EL TORITO SPECIFICATION", 23u);
  br[71] = 20u; /* Boot Catalog LBA = 20 */

  /* Sector 18: Volume Descriptor Set Terminator */
  uint8_t *term = iso + 18u * ISO_SEC;
  term[0] = 0xFFu; memcpy(term + 1, "CD001", 5u); term[6] = 1u;

  /* Sector 19: Root directory (. and ..) */
  uint8_t *rdir = iso + 19u * ISO_SEC;
  rdir[0] = 34u; iso_both32(rdir + 2, 19u); iso_both32(rdir + 10, ISO_SEC);
  rdir[25] = 0x02u; iso_both16(rdir + 28, 1u); rdir[32] = 1u; rdir[33] = 0u;
  rdir[34] = 34u; iso_both32(rdir + 36, 19u); iso_both32(rdir + 44, ISO_SEC);
  rdir[59] = 0x02u; iso_both16(rdir + 62, 1u); rdir[66] = 1u; rdir[67] = 1u;

  /* Sector 20: El Torito Boot Catalog (UEFI Platform ID = 0xEF, Load RBA = 21) */
  uint8_t *cat = iso + 20u * ISO_SEC;
  cat[0] = 0x01u; cat[1] = 0xEFu; /* Validation entry: UEFI */
  cat[30] = 0x55u; cat[31] = 0xAAu;
  uint16_t sum = 0;
  for (int i = 0; i < 32; i += 2) sum = (uint16_t)(sum + (uint16_t)(cat[i] | ((uint16_t)cat[i + 1] << 8)));
  uint16_t chk = (uint16_t)(0u - sum);
  cat[28] = (uint8_t)(chk & 0xFFu); cat[29] = (uint8_t)(chk >> 8);

  uint8_t *def = cat + 32;
  def[0] = 0x88u; /* Bootable */
  def[1] = 0x00u; /* No emulation */
  def[6] = (uint8_t)(ESP_SECS & 0xFFu); def[7] = (uint8_t)(ESP_SECS >> 8);
  def[8] = 21u;   /* Load RBA = sector 21 */

  /* Sectors 21..740: Embedded FAT12 EFI System Partition */
  memcpy(iso + 21u * ISO_SEC, esp, ESP_BYTES);
  free(esp);

  bool wrote = oci_write_bytes(iso_path, iso, (size_t)TOTAL_ISO_SECS * ISO_SEC);
  free(iso);
  if (!wrote) {
    fprintf(stderr, "holo-compiler pack-iso: failed writing %s\n", iso_path);
    return 1;
  }
  printf("[holo-compiler] built bootable UEFI ISO -> %s (%llu bytes, El Torito 0xEF + FAT12 ESP)\n",
         iso_path, (unsigned long long)((size_t)TOTAL_ISO_SECS * ISO_SEC));
  return 0;
}
