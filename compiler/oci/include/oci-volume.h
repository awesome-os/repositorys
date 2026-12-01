/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/oci/oci-volume.h - Self-contained B8G Volume/Executable (`.b8g`) packer,
 * zero-dependency El Torito UEFI ISO 9660 (`awesome-os.iso`) builder, and
 * flat-CAS `ls` inspector (`txt` / `bin` content-kind metadata).
 */
#pragma once

#include "oci-build.h"
#include "b8g-lattice.h"
#if !defined(_WIN32)
#include <dirent.h>
#endif

/* Single-slab B8G Volume layout (shared by bare-metal UEFI, mmap, and JS SAB) */
typedef struct {
  uint64_t magic;       /* B8G_VTABLE_MAGIC_V3 = 0x42384733 */
  uint64_t version;     /* 3 */
  uint64_t count;       /* number of sorted entries */
  uint64_t total_bytes; /* total byte length of the volume */
  uint64_t reserved[2]; /* 48 bytes */
} b8g_slab_hdr_t;

typedef struct {
  uint64_t key_hash64;  /* FNV-1a 64-bit hash of entry name */
  uint64_t blob_off;    /* 64-byte-aligned byte offset from start of volume */
  uint64_t blob_len;    /* byte length of payload */
  char     name[39];    /* NUL-terminated entry name */
  uint8_t  kind;        /* B8G_BLOB_BIN (0) or B8G_BLOB_TXT (1) */
} b8g_slab_entry_t;     /* 64 bytes */

static size_t align64(size_t n) { return (n + 63u) & ~(size_t)63u; }

/* Pack a StealifyLang .mts module (+ optional `--embed=<name>:<file>` vol/txt/bin
 * entries) directly into a single flat `.b8g` Volume. */
static int cmd_pack_vol(const char *mts_path, const char *out_vol_path,
                        int extra_argc, char **extra_argv) {
  char *src = host_read_text_file(mts_path);
  if (!src) {
    fprintf(stderr, "b8g-build pack-vol: failed to read %s\n", mts_path);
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

  /* Extract optional run lattice (`export const CONTAINER_*`) before freeing AST */
  bool has_lattice = false;
  const char *pol_display = "headless";
  const char *pol_locality = "local-ram";
  const char *pol_persona = "consumer";
  const char *pol_lifetime = "oneshot";
  if (ok) {
    for (uint32_t i = 0; i < prog->const_count; ++i) {
      if (!prog->consts[i].exported) continue;
      if (strcmp(prog->consts[i].name, "CONTAINER_DISPLAY") == 0) {
        pol_display = oci_display_str(prog->consts[i].val); has_lattice = true;
      } else if (strcmp(prog->consts[i].name, "CONTAINER_LOCALITY") == 0) {
        pol_locality = oci_locality_str(prog->consts[i].val); has_lattice = true;
      } else if (strcmp(prog->consts[i].name, "CONTAINER_PERSONA") == 0) {
        pol_persona = oci_persona_str(prog->consts[i].val); has_lattice = true;
      } else if (strcmp(prog->consts[i].name, "CONTAINER_LIFETIME") == 0) {
        pol_lifetime = oci_lifetime_str(prog->consts[i].val); has_lattice = true;
      }
    }
  }
  free(prog);
  free(src);
  if (!ok || export_count == 0u) {
    fprintf(stderr, "b8g-build pack-vol: failed compiling %s\n", mts_path);
    return 1;
  }

  /* Slice each exported function into a position-independent b8g-b8g block */
  b8g_slab_entry_t entries[B8G_BIN_MAX_EXPORTS];
  uint8_t *payloads[B8G_BIN_MAX_EXPORTS];
  memset(payloads, 0, sizeof(payloads));
  uint32_t n = 0;
  for (uint32_t i = 0; i < export_count && n < B8G_BIN_MAX_EXPORTS; ++i) {
    uint32_t base_pc = exports[i].pc, len = exports[i].insn_len;
    if (len == 0u || len > 256u) continue;
    uint32_t *fw = (uint32_t *)malloc((size_t)len * sizeof(uint32_t));
    if (!fw) continue;
    for (uint32_t k = 0; k < len; ++k) {
      uint32_t w = code[base_pc + k];
      uint32_t op = (w >> 26) & 0x3Fu;
      if (op == B8G_OP_JMP || op == B8G_OP_BEQ || op == B8G_OP_BNE || op == B8G_OP_BLT) {
        uint32_t t = w & 0x3FFFu;
        if (t >= base_pc) t -= base_pc;
        w = (w & ~0x3FFFu) | (t & 0x3FFFu);
      }
      fw[k] = w;
    }
    memset(&entries[n], 0, sizeof(entries[n]));
    entries[n].key_hash64 = holo_fnv1a64(exports[i].name);
    entries[n].blob_len = (uint64_t)len * sizeof(uint32_t);
    snprintf(entries[n].name, sizeof(entries[n].name), "%s", exports[i].name);
    entries[n].kind = B8G_BLOB_EXE;
    payloads[n] = (uint8_t *)fw;
    n++;
  }

  /* Auto-stamp `b8g.lattice` (txt) iff `export const CONTAINER_*` is declared */
  if (has_lattice && n < B8G_BIN_MAX_EXPORTS) {
    char pjson[256];
    int plen = snprintf(
        pjson, sizeof(pjson),
        "{\"display\":\"%s\",\"locality\":\"%s\",\"persona\":\"%s\",\"lifetime\":\"%s\"}",
        pol_display, pol_locality, pol_persona, pol_lifetime);
    uint8_t *pbuf = (uint8_t *)malloc((size_t)plen);
    if (pbuf) {
      memcpy(pbuf, pjson, (size_t)plen);
      memset(&entries[n], 0, sizeof(entries[n]));
      entries[n].key_hash64 = holo_fnv1a64("b8g.lattice");
      entries[n].blob_len = (uint64_t)plen;
      snprintf(entries[n].name, sizeof(entries[n].name), "b8g.lattice");
      entries[n].kind = B8G_BLOB_TXT;
      payloads[n] = pbuf;
      n++;
    }
  }

  /* Optional `--embed=<name>:<file>` entries (auto-typed: vol / txt / exe / bin) */
  for (int i = 0; i < extra_argc && n < B8G_BIN_MAX_EXPORTS; ++i) {
    if (strncmp(extra_argv[i], "--embed=", 8) != 0) continue;
    const char *spec = extra_argv[i] + 8;
    const char *colon = strchr(spec, ':');
    if (!colon || colon == spec || colon[1] == '\0') continue;
    char ename[39] = {0};
    size_t nlen = (size_t)(colon - spec);
    if (nlen >= sizeof(ename)) nlen = sizeof(ename) - 1u;
    memcpy(ename, spec, nlen);
    const char *epath = colon + 1;
    long esz = oci_file_size(epath);
    if (esz <= 0 || esz > 1024 * 1024) {
      fprintf(stderr, "b8g-build pack-vol: failed to read embed %s\n", epath);
      for (uint32_t j = 0; j < n; ++j) free(payloads[j]);
      return 1;
    }
    uint8_t *ebuf = (uint8_t *)malloc((size_t)esz);
    FILE *ef = fopen(epath, "rb");
    if (!ebuf || !ef || fread(ebuf, 1u, (size_t)esz, ef) != (size_t)esz) {
      if (ef) fclose(ef);
      free(ebuf);
      for (uint32_t j = 0; j < n; ++j) free(payloads[j]);
      return 1;
    }
    fclose(ef);
    memset(&entries[n], 0, sizeof(entries[n]));
    entries[n].key_hash64 = holo_fnv1a64(ename);
    entries[n].blob_len = (uint64_t)esz;
    snprintf(entries[n].name, sizeof(entries[n].name), "%s", ename);
    entries[n].kind = oci_detect_kind_bytes(ebuf, (size_t)esz);
    payloads[n] = ebuf;
    n++;
  }

  /* Sort entries by key_hash64 (keep payloads in sync) */
  for (uint32_t i = 1u; i < n; ++i) {
    b8g_slab_entry_t ke = entries[i];
    uint8_t *kp = payloads[i];
    uint32_t j = i;
    while (j > 0u && ke.key_hash64 < entries[j - 1u].key_hash64) {
      entries[j] = entries[j - 1u];
      payloads[j] = payloads[j - 1u];
      --j;
    }
    entries[j] = ke;
    payloads[j] = kp;
  }

  size_t off = align64(sizeof(b8g_slab_hdr_t) + (size_t)n * sizeof(b8g_slab_entry_t));
  for (uint32_t i = 0; i < n; ++i) {
    entries[i].blob_off = (uint64_t)off;
    off += align64((size_t)entries[i].blob_len);
  }

  uint8_t *buf = (uint8_t *)calloc(1u, off);
  if (!buf) {
    for (uint32_t i = 0; i < n; ++i) free(payloads[i]);
    return 1;
  }
  b8g_slab_hdr_t hdr = { (uint64_t)B8G_VTABLE_MAGIC_V3, 3u, (uint64_t)n, (uint64_t)off, { 0u, 0u } };
  memcpy(buf, &hdr, sizeof(hdr));
  memcpy(buf + sizeof(hdr), entries, (size_t)n * sizeof(b8g_slab_entry_t));
  for (uint32_t i = 0; i < n; ++i) {
    memcpy(buf + entries[i].blob_off, payloads[i], (size_t)entries[i].blob_len);
    free(payloads[i]);
  }

  bool wrote = oci_write_bytes(out_vol_path, buf, off);
  free(buf);
  if (!wrote) {
    fprintf(stderr, "b8g-build pack-vol: failed writing %s\n", out_vol_path);
    return 1;
  }
  printf("[b8g-build] packed B8G Volume -> %s (%u entries, %llu bytes)\n",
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
    fprintf(stderr, "b8g-build pack-iso: failed to read %s or %s\n", efi_path, vol_path);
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
    fprintf(stderr, "b8g-build pack-iso: failed writing %s\n", iso_path);
    return 1;
  }
  printf("[b8g-build] built bootable UEFI ISO -> %s (%llu bytes, El Torito 0xEF + FAT12 ESP)\n",
         iso_path, (unsigned long long)((size_t)TOTAL_ISO_SECS * ISO_SEC));
  return 0;
}

/* ---- Minimal POSIX ustar + FROM scratch OCI `.tar` Builder (`wslc load`) ---- */

typedef struct {
  uint8_t *data;
  size_t len, cap;
} tar_buf_t;

static bool tar_append(tar_buf_t *tb, const void *src, size_t n) {
  if (tb->len + n > tb->cap) {
    size_t ncap = tb->cap ? tb->cap * 2u : 65536u;
    while (ncap < tb->len + n) ncap *= 2u;
    uint8_t *p = (uint8_t *)realloc(tb->data, ncap);
    if (!p) return false;
    tb->data = p;
    tb->cap = ncap;
  }
  memcpy(tb->data + tb->len, src, n);
  tb->len += n;
  return true;
}

static bool tar_add_file(tar_buf_t *tb, const char *name, const void *data,
                         size_t sz, unsigned mode) {
  uint8_t hdr[512];
  memset(hdr, 0, sizeof(hdr));
  snprintf((char *)hdr, 100u, "%s", name);
  snprintf((char *)hdr + 100, 8u, "%07o", mode);
  snprintf((char *)hdr + 108, 8u, "0000000");
  snprintf((char *)hdr + 116, 8u, "0000000");
  snprintf((char *)hdr + 124, 12u, "%011llo", (unsigned long long)sz);
  snprintf((char *)hdr + 136, 12u, "00000000000");
  memset(hdr + 148, ' ', 8u);
  hdr[156] = '0'; /* regular file */
  memcpy(hdr + 257, "ustar", 6u);
  hdr[263] = '0'; hdr[264] = '0';
  unsigned sum = 0;
  for (size_t i = 0; i < 512u; ++i) sum += hdr[i];
  snprintf((char *)hdr + 148, 8u, "%06o", sum);
  hdr[154] = '\0'; hdr[155] = ' ';
  if (!tar_append(tb, hdr, 512u)) return false;
  if (sz > 0u && !tar_append(tb, data, sz)) return false;
  size_t pad = (512u - (sz & 511u)) & 511u;
  if (pad > 0u) {
    uint8_t z[512];
    memset(z, 0, pad);
    if (!tar_append(tb, z, pad)) return false;
  }
  return true;
}

static bool tar_finish(tar_buf_t *tb) {
  uint8_t z[1024];
  memset(z, 0, sizeof(z));
  return tar_append(tb, z, sizeof(z));
}

static int cmd_pack_oci_tar(const char *elf_path, const char *vol_path, const char *tar_path) {
  size_t elf_len = 0, vol_len = 0;
  uint8_t *elf = read_bin_all(elf_path, &elf_len);
  uint8_t *vol = read_bin_all(vol_path, &vol_len);
  if (!elf || !vol) {
    free(elf); free(vol);
    fprintf(stderr, "b8g-build pack-oci-tar: failed to read %s or %s\n", elf_path, vol_path);
    return 1;
  }

  /* 1. Build single FROM-scratch rootfs layer tar containing /b8g-boot + /init.b8g */
  tar_buf_t layer = { NULL, 0, 0 };
  bool ok = tar_add_file(&layer, "b8g-boot", elf, elf_len, 0755u) &&
            tar_add_file(&layer, "init.b8g", vol, vol_len, 0644u) &&
            tar_finish(&layer);
  free(elf); free(vol);
  if (!ok) { free(layer.data); return 1; }

  char layer_sha[65] = {0};
  sha256_mem(layer.data, layer.len, layer_sha);

  /* 2. Build OCI image config + manifest + index.json + Docker manifest.json */
  char cfg_json[1024];
  int cfg_len = snprintf(
      cfg_json, sizeof(cfg_json),
      "{\"architecture\":\"amd64\",\"os\":\"linux\","
      "\"config\":{\"Entrypoint\":[\"/b8g-boot\"]},"
      "\"rootfs\":{\"type\":\"layers\",\"diff_ids\":[\"sha256:%s\"]}}\n",
      layer_sha);
  char cfg_sha[65] = {0};
  sha256_mem(cfg_json, (size_t)cfg_len, cfg_sha);

  char man_json[1024];
  int man_len = snprintf(
      man_json, sizeof(man_json),
      "{\"schemaVersion\":2,\"mediaType\":\"application/vnd.oci.image.manifest.v1+json\","
      "\"config\":{\"mediaType\":\"application/vnd.oci.image.config.v1+json\","
      "\"digest\":\"sha256:%s\",\"size\":%d},"
      "\"layers\":[{\"mediaType\":\"application/vnd.oci.image.layer.v1.tar\","
      "\"digest\":\"sha256:%s\",\"size\":%llu}]}\n",
      cfg_sha, cfg_len, layer_sha, (unsigned long long)layer.len);
  char man_sha[65] = {0};
  sha256_mem(man_json, (size_t)man_len, man_sha);

  char idx_json[1024];
  int idx_len = snprintf(
      idx_json, sizeof(idx_json),
      "{\"schemaVersion\":2,\"mediaType\":\"application/vnd.oci.image.index.v1+json\","
      "\"manifests\":[{\"mediaType\":\"application/vnd.oci.image.manifest.v1+json\","
      "\"digest\":\"sha256:%s\",\"size\":%d,"
      "\"annotations\":{\"org.opencontainers.image.ref.name\":\"awesome-os:b8g\"}}]}\n",
      man_sha, man_len);

  char docker_man[1024];
  int dman_len = snprintf(
      docker_man, sizeof(docker_man),
      "[{\"Config\":\"blobs/sha256/%s\",\"RepoTags\":[\"awesome-os:b8g\"],"
      "\"Layers\":[\"blobs/sha256/%s\"]}]\n",
      cfg_sha, layer_sha);

  const char *layout = "{\"imageLayoutVersion\":\"1.0.0\"}\n";
  char p_layer[128], p_cfg[128], p_man[128];
  snprintf(p_layer, sizeof(p_layer), "blobs/sha256/%s", layer_sha);
  snprintf(p_cfg, sizeof(p_cfg), "blobs/sha256/%s", cfg_sha);
  snprintf(p_man, sizeof(p_man), "blobs/sha256/%s", man_sha);

  tar_buf_t out = { NULL, 0, 0 };
  ok = tar_add_file(&out, "oci-layout", layout, strlen(layout), 0644u) &&
       tar_add_file(&out, "index.json", idx_json, (size_t)idx_len, 0644u) &&
       tar_add_file(&out, "manifest.json", docker_man, (size_t)dman_len, 0644u) &&
       tar_add_file(&out, p_cfg, cfg_json, (size_t)cfg_len, 0644u) &&
       tar_add_file(&out, p_man, man_json, (size_t)man_len, 0644u) &&
       tar_add_file(&out, p_layer, layer.data, layer.len, 0644u) &&
       tar_finish(&out);
  free(layer.data);
  if (!ok || !oci_write_bytes(tar_path, out.data, out.len)) {
    free(out.data);
    fprintf(stderr, "b8g-build pack-oci-tar: failed writing %s\n", tar_path);
    return 1;
  }
  printf("[b8g-build] built FROM-scratch Linux OCI image -> %s (%llu bytes, awesome-os:b8g)\n",
         tar_path, (unsigned long long)out.len);
  free(out.data);
  return 0;
}

/* ---- Native `holo-boot`: host .b8g boot + materialized --uefi / --libcontainer ---- */

static const b8g_slab_entry_t *slab_find_fn(const uint8_t *vol, size_t vol_len,
                                            const char *fn_name) {
  if (!vol || vol_len < sizeof(b8g_slab_hdr_t)) return NULL;
  const b8g_slab_hdr_t *h = (const b8g_slab_hdr_t *)vol;
  if (h->magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || h->version != 3u) return NULL;
  const b8g_slab_entry_t *ents = (const b8g_slab_entry_t *)(vol + sizeof(b8g_slab_hdr_t));
  uint64_t want = holo_fnv1a64(fn_name);
  uint64_t lo = 0u, hi = h->count;
  while (lo < hi) {
    uint64_t mid = lo + ((hi - lo) >> 1);
    if (ents[mid].key_hash64 < want) lo = mid + 1u;
    else if (ents[mid].key_hash64 > want) hi = mid;
    else return &ents[mid];
  }
  return NULL;
}

typedef struct {
  const uint8_t *arena_mem;
  b8g_task_arena_t *ring_arena;
} slab_stream_ctx_t;

static uint32_t slab_stream_handler(void *vctx, b8g_ring_entry_t *entry, void *arena) {
  (void)arena;
  slab_stream_ctx_t *sctx = (slab_stream_ctx_t *)vctx;
  if (!sctx || !entry || !sctx->arena_mem) return B8G_STATUS_OK;
  if (entry->opcode == B8G_SI_OP_STREAM_PUSH) {
    uint32_t n = entry->payload_len;
    if (n == 0u) {
      const uint8_t *p = sctx->arena_mem;
      uint64_t len64 = ((uint64_t)p[0])       | ((uint64_t)p[1] << 8)  |
                       ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
                       ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
                       ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
      n = (len64 > 255u) ? 255u : (uint32_t)len64;
    } else if (n > 255u) {
      n = 255u;
    }
    uint32_t off = entry->payload_off & 0xFFFu;
    if (off + n > 4096u) n = 4096u - off;
    if (n > 0u) fwrite(sctx->arena_mem + off, 1u, n, stdout);
    entry->tag[0] = n;
    if (sctx->ring_arena) {
      sctx->ring_arena->sq_head = 0u;
      sctx->ring_arena->sq_tail = 1u;
      sctx->ring_arena->cq_head = sctx->ring_arena->cq_tail;
    }
  }
  return B8G_STATUS_OK;
}

static uint32_t slab_boot_gate(void *ctx, uint64_t lock, uint64_t required_mask) {
  (void)ctx; (void)lock; (void)required_mask;
  return B8G_GATE_ALLOW;
}

static bool slab_run_fn(const uint8_t *vol, size_t vol_len, const char *fn_name,
                        uint64_t a0, uint64_t a1, uint64_t *out) {
  const b8g_slab_entry_t *e = slab_find_fn(vol, vol_len, fn_name);
  if (!e || e->blob_len == 0u || e->blob_off + e->blob_len > vol_len) return false;
  uint8_t arena_mem[4096];
  b8g_task_arena_t arena;
  b8g_ring_entry_t sq[4], cq[4];
  memset(arena_mem, 0, sizeof(arena_mem));
  memset(&arena, 0, sizeof(arena));
  memset(sq, 0, sizeof(sq));
  memset(cq, 0, sizeof(cq));
  arena.magic = B8G_ARENA_MAGIC_V3;
  arena.abi_version = B8G_ARENA_VERSION;
  arena.state = B8G_TASK_STATE_LIVE;
  arena.sq_head = 0u;
  arena.sq_tail = 1u;
  sq[0].opcode = B8G_SI_OP_STREAM_PUSH;
  sq[0].cap_handle = 1u;
  sq[0].payload_off = 8u;
  sq[0].payload_len = 0u;

  static const b8g_guard_vtable_t kSlabGuard = {
      { B8G_VTABLE_MAGIC_V3, B8G_GUARD_ABI_VERSION, (uint32_t)sizeof(b8g_guard_vtable_t), 0u, 0u, 0u },
      NULL, slab_boot_gate, NULL, NULL
  };
  slab_stream_ctx_t sctx = { arena_mem, &arena };
  b8g_kernel_t k;
  b8g_kernel_init(&k, &kSlabGuard);
  b8g_cap_spec_t cap = {
      1u, 0u, slab_stream_handler, &sctx, 0x101u,
      B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE
  };
  b8g_task_spec_t spec = {
      B8G_TASK_SPEC_HEADER_INIT(0u, 0u), NULL, &cap, 1u, 1u
  };
  uint32_t tid = 0u;
  b8g_err_t mat_err = b8g_kernel_materialize(&k, &spec, NULL, 0u, &tid);

  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.r[1] = a0;
  cpu.r[2] = a1;
  cpu.c[0].base = arena_mem;
  cpu.c[0].len = sizeof(arena_mem);
  cpu.c[0].mask = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE;
  cpu.c[0].gen = 1u;
  cpu.c[0].tag = true;
  if (mat_err == B8G_OK) b8g_cpu_attach_ring(&cpu, &k, tid, &arena, sq, cq, 4u);

  const uint32_t *code = (const uint32_t *)(vol + e->blob_off);
  b8g_cpu_trap_t trap = b8g_cpu_run(&cpu, code, (uint32_t)(e->blob_len / 4u), 4096u);
  if (mat_err == B8G_OK) (void)b8g_kernel_release(&k, tid);
  if (trap != B8G_TRAP_HALTED) return false;
  if (out) *out = cpu.r[0];
  return true;
}

enum { BOOT_STUB_ELF = 0, BOOT_STUB_UEFI = 1, BOOT_STUB_WEB = 2 };

static bool holo_materialize_boot_stub(const char *root, int kind,
                                       char *out_path, size_t cap) {
  char boot_dir[640], bin_dir[640];
  snprintf(boot_dir, sizeof(boot_dir), "%s%scompiler%sout%sboot",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
  holo_mkdir(boot_dir);
  snprintf(bin_dir, sizeof(bin_dir), "%s%scompiler%sout%soci%sbin",
           root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
  const char *fname = (kind == BOOT_STUB_UEFI) ? "b8g-boot.efi"
                    : (kind == BOOT_STUB_WEB)  ? "b8g-boot.wasm"
                                               : "b8g-boot.elf";
  snprintf(out_path, cap, "%s%s%s", boot_dir, HOLO_SEP_STR, fname);
  if (holo_exists(out_path)) return true;

  const char *src = (kind == BOOT_STUB_UEFI) ? "uefi-boot.c"
                  : (kind == BOOT_STUB_WEB)  ? "web-boot.c"
                                             : "linux-boot.c";
  const char *tgt = (kind == BOOT_STUB_UEFI) ? "x86_64-unknown-windows-msvc -mno-red-zone"
                  : (kind == BOOT_STUB_WEB)  ? "wasm32-unknown-unknown"
                                             : "x86_64-unknown-linux-none -fno-pic -fno-pie -mno-red-zone";
  char o0[640], o1[640], o2[640], cmd[2048];
  snprintf(o0, sizeof(o0), "%s%s.stub-0.o", boot_dir, HOLO_SEP_STR);
  snprintf(o1, sizeof(o1), "%s%s.stub-1.o", boot_dir, HOLO_SEP_STR);
  snprintf(o2, sizeof(o2), "%s%s.stub-2.o", boot_dir, HOLO_SEP_STR);

  const char *files[3] = { src, "b8g-kernel.c", "b8g-cpu.c" };
  const char *objs[3] = { o0, o1, o2 };
  for (int i = 0; i < 3; ++i) {
    snprintf(cmd, sizeof(cmd),
             HOLO_CMD_OPEN "\"%s%sclang%s\" -target %s -ffreestanding -fno-stack-protector "
             "-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -I\"%s%skernel\" -I\"%s%ssysroot%sinclude\" "
             "-c \"%s%skernel%s%s%s%s\" -o \"%s\"" HOLO_CMD_CLOSE,
             bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT, tgt, root, HOLO_SEP_STR,
             root, HOLO_SEP_STR, HOLO_SEP_STR,
             root, HOLO_SEP_STR, HOLO_SEP_STR,
             (i == 0) ? "boot" : "", (i == 0) ? HOLO_SEP_STR : "", files[i], objs[i]);
    if (system(cmd) != 0) return false;
  }
  if (kind == BOOT_STUB_UEFI) {
    snprintf(cmd, sizeof(cmd),
             HOLO_CMD_OPEN "\"%s%slld-link%s\" /subsystem:efi_application /entry:efi_main /nodefaultlib "
             "/out:\"%s\" \"%s\" \"%s\" \"%s\"" HOLO_CMD_CLOSE,
             bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT, out_path, o0, o1, o2);
  } else if (kind == BOOT_STUB_WEB) {
    snprintf(cmd, sizeof(cmd),
             HOLO_CMD_OPEN "\"%s%swasm-ld%s\" --no-entry --allow-undefined --strip-all "
             "--export=b8g_vol_buf --export=b8g_vol_cap --export=b8g_boot_web "
             "-o \"%s\" \"%s\" \"%s\" \"%s\"" HOLO_CMD_CLOSE,
             bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT, out_path, o0, o1, o2);
  } else {
    snprintf(cmd, sizeof(cmd),
             HOLO_CMD_OPEN "\"%s%sld.lld%s\" -static -nostdlib -s -e _start -o \"%s\" \"%s\" \"%s\" \"%s\"" HOLO_CMD_CLOSE,
             bin_dir, HOLO_SEP_STR, HOLO_EXE_EXT, out_path, o0, o1, o2);
  }
  int rc = system(cmd);
  remove(o0); remove(o1); remove(o2);
  return rc == 0;
}

static int cmd_holo_boot(const char *root, int argc, char **argv, int start) {
  const char *input = NULL, *out = NULL;
  bool as_uefi = false, as_libcontainer = false, as_web = false;
  for (int i = start; i < argc; ++i) {
    if (strcmp(argv[i], "--uefi") == 0) as_uefi = true;
    else if (strcmp(argv[i], "--libcontainer") == 0) as_libcontainer = true;
    else if (strcmp(argv[i], "--web") == 0) as_web = true;
    else if (strncmp(argv[i], "--out=", 6) == 0) out = argv[i] + 6;
    else if (!input) input = argv[i];
  }
  if (as_web) {
    char stub_path[640];
    if (!holo_materialize_boot_stub(root, BOOT_STUB_WEB, stub_path, sizeof(stub_path))) {
      fprintf(stderr, "b8g-boot: failed materializing b8g-boot.wasm\n");
      return 1;
    }
    if (out && strcmp(out, stub_path) != 0 && !oci_copy_file(stub_path, out)) {
      fprintf(stderr, "b8g-boot: failed writing %s\n", out);
      return 1;
    }
    const char *final_p = out ? out : stub_path;
    printf("[b8g-boot] materialized WebAssembly boot adapter -> %s (%ld bytes)\n",
           final_p, oci_file_size(final_p));
    return 0;
  }
  if (!input) {
    fprintf(stderr, "usage: b8g-boot [--uefi | --libcontainer | --web] [init.b8g | src.mts] [--out=<iso|tar|wasm>]\n");
    return 1;
  }

  /* If given a .mts source directly, compile it to a temporary .b8g Volume */
  char tmp_vol[640] = {0};
  const char *vol_path = input;
  if (host_has_suffix(input, ".mts") || host_has_suffix(input, ".ts")) {
    snprintf(tmp_vol, sizeof(tmp_vol), "%s%scompiler%sout%sboot%s.b8g-boot-tmp.b8g",
             root, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR);
    if (cmd_pack_vol(input, tmp_vol, 0, NULL) != 0) return 1;
    vol_path = tmp_vol;
  }

  int rc = 0;
  if (as_uefi || as_libcontainer) {
    if (!out) {
      fprintf(stderr, "b8g-boot: missing --out=<%s>\n", as_uefi ? "out.iso" : "out.tar");
      if (tmp_vol[0]) remove(tmp_vol);
      return 1;
    }
    char stub_path[640];
    if (!holo_materialize_boot_stub(root, as_uefi ? BOOT_STUB_UEFI : BOOT_STUB_ELF,
                                    stub_path, sizeof(stub_path))) {
      fprintf(stderr, "b8g-boot: failed materializing %s\n", as_uefi ? "b8g-boot.efi" : "b8g-boot.elf");
      if (tmp_vol[0]) remove(tmp_vol);
      return 1;
    }
    rc = as_uefi ? cmd_pack_iso(stub_path, vol_path, out)
                 : cmd_pack_oci_tar(stub_path, vol_path, out);
  } else {
    size_t vlen = 0;
    uint8_t *vol = read_bin_all(vol_path, &vlen);
    if (!vol || vlen < sizeof(b8g_slab_hdr_t)) {
      free(vol);
      fprintf(stderr, "b8g-boot: failed reading .b8g Volume %s\n", vol_path);
      if (tmp_vol[0]) remove(tmp_vol);
      return 1;
    }
    const b8g_slab_hdr_t *vh = (const b8g_slab_hdr_t *)vol;
    printf("=======================================================\n");
    printf(" AwesomeOs B8G Microkernel (Native b8g-boot Host)\n");
    printf("=======================================================\n");
    printf("[boot]   loaded %s (%llu bytes, %llu entries)\n",
           vol_path, (unsigned long long)vlen, (unsigned long long)vh->count);

    /* Fail closed on passive .b8g Volumes or lattice admissibility violations */
    const b8g_slab_entry_t *pol = slab_find_fn(vol, vlen, "b8g.lattice");
    if (!pol || pol->kind != B8G_BLOB_TXT || pol->blob_len == 0u ||
        pol->blob_off + pol->blob_len > vlen) {
      fprintf(stderr, "[deny]   passive .b8g Volume (no b8g.lattice) — refusing to boot\n");
      free(vol);
      if (tmp_vol[0]) remove(tmp_vol);
      return 1;
    }
    b8g_lattice_t host_pol = {
        B8G_BOUNDARY_HOST_WIN32, B8G_DISPLAY_HEADLESS, B8G_LIFETIME_DAEMON,
        B8G_TRANSPORT_ARENA, B8G_LOCALITY_LOCAL_RAM, B8G_PERSONA_CONSUMER,
        0u, 0u, 0u, 1u, 0u
    };
    uint32_t pol_viol = 0u;
    if (!b8g_lattice_admit_json(&host_pol, (const char *)(vol + pol->blob_off),
                                (size_t)pol->blob_len, NULL, &pol_viol)) {
      fprintf(stderr, "[deny]   b8g-lattice rejected lattice (violations=0x%x)\n",
              (unsigned)pol_viol);
      free(vol);
      if (tmp_vol[0]) remove(tmp_vol);
      return 1;
    }
    printf("[lattice] ADMIT %.*s\n", (int)pol->blob_len, (const char *)(vol + pol->blob_off));
    const uint64_t boot_caps = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE;
    uint64_t r_init = 0, r_ready = 0, r_main = 0;
    if (slab_run_fn(vol, vlen, "init", 0u, 0u, &r_init) &&
        slab_run_fn(vol, vlen, "readiness", boot_caps, 0u, &r_ready) &&
        r_init != 0u && r_ready != 0u &&
        slab_run_fn(vol, vlen, "main", boot_caps, 0u, &r_main)) {
      printf("[b8g]    init()                => %llu\n", (unsigned long long)r_init);
      printf("[b8g]    readiness(caps)       => %llu\n", (unsigned long long)r_ready);
      printf("[b8g]    main(caps)            => %llu\n", (unsigned long long)r_main);
      /* Materialize & boot any nested `vol` (.b8g) child containers embedded in this volume */
      const b8g_slab_entry_t *ents = (const b8g_slab_entry_t *)(vol + sizeof(b8g_slab_hdr_t));
      for (uint64_t i = 0; i < vh->count; ++i) {
        if (ents[i].kind != B8G_BLOB_VOL) continue;
        if (ents[i].blob_off + ents[i].blob_len > vlen) continue;
        const uint8_t *cv = vol + ents[i].blob_off;
        size_t clen = (size_t)ents[i].blob_len;
        const b8g_slab_hdr_t *ch = (const b8g_slab_hdr_t *)cv;
        if (clen < sizeof(b8g_slab_hdr_t) || ch->magic != (uint64_t)B8G_VTABLE_MAGIC_V3) continue;
        uint64_t cres = 0;
        if (slab_run_fn(cv, clen, "main", boot_caps, 0u, &cres)) {
          printf("[vol]    nested %s.b8g (%llu B, %llu blobs) main(caps) => %llu\n",
                 ents[i].name, (unsigned long long)clen, (unsigned long long)ch->count,
                 (unsigned long long)cres);
        } else if (slab_run_fn(cv, clen, "init", 0u, 0u, &cres)) {
          printf("[vol]    nested %s.b8g (%llu B, %llu blobs) init() => %llu\n",
                 ents[i].name, (unsigned long long)clen, (unsigned long long)ch->count,
                 (unsigned long long)cres);
        }
      }
      (void)slab_run_fn(vol, vlen, "preStop", 0u, 0u, NULL);
      (void)slab_run_fn(vol, vlen, "dispose", 0u, 0u, NULL);
      printf("[ok]     AwesomeOs native b8g-boot PASSED!\n");
    } else {
      fprintf(stderr, "[fail]   B8G lifecycle execution failed\n");
      rc = 1;
    }
    free(vol);
  }

  if (tmp_vol[0]) remove(tmp_vol);
  return rc;
}

/* ---- Flat-CAS `ls`: display `txt` / `bin` kind from metadata or content ---- */

static bool ls_extract_u64(const char *obj, const char *key, uint64_t *out) {
  char pat[64];
  snprintf(pat, sizeof(pat), "\"%s\"", key);
  const char *p = strstr(obj, pat);
  if (!p) return false;
  p += strlen(pat);
  while (*p == ' ' || *p == '\t' || *p == ':') ++p;
  if (*p < '0' || *p > '9') return false;
  *out = (uint64_t)strtoull(p, NULL, 10);
  return true;
}

static const char *ls_print_oci_desc(const char *oci_dir, const char *obj_start,
                                     const char *obj_end) {
  size_t len = (size_t)(obj_end - obj_start);
  char *slice = (char *)malloc(len + 1u);
  if (!slice) return obj_end;
  memcpy(slice, obj_start, len);
  slice[len] = '\0';

  char mt[128] = {0}, dig[160] = {0}, kind[16] = {0}, fn_name[64] = {0};
  uint64_t sz = 0;
  extract_json_str(slice, "mediaType", mt, sizeof(mt));
  extract_json_str(slice, "digest", dig, sizeof(dig));
  ls_extract_u64(slice, "size", &sz);
  bool has_kind = extract_json_str(slice, "app.b8g.kind", kind, sizeof(kind));
  bool has_fn = extract_json_str(slice, "app.b8g.fn", fn_name, sizeof(fn_name));
  free(slice);

  if (!has_kind && strncmp(dig, "sha512:", 7) == 0) {
    char bpath[768];
    snprintf(bpath, sizeof(bpath), "%s%sblobs%ssha512%s%s",
             oci_dir, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, dig + 7);
    if (!holo_exists(bpath)) {
      const char *st = getenv("HOLO_CAS_STORE");
      if (st && st[0] != '\0') {
        snprintf(bpath, sizeof(bpath), "%s%sblobs%ssha512%s%s",
                 st, HOLO_SEP_STR, HOLO_SEP_STR, HOLO_SEP_STR, dig + 7);
      }
    }
    snprintf(kind, sizeof(kind), "%s",
             holo_exists(bpath) ? oci_kind_str(oci_detect_kind_file(bpath)) : "bin");
  }
  if (dig[0] != '\0') {
    char short_dig[24] = {0};
    snprintf(short_dig, sizeof(short_dig), "%.19s", dig);
    if (has_fn) {
      printf("%-4s  %-8llu  %-19s  %s (%s)\n",
             kind[0] ? kind : "bin", (unsigned long long)sz, short_dig, mt, fn_name);
    } else {
      printf("%-4s  %-8llu  %-19s  %s\n",
             kind[0] ? kind : "bin", (unsigned long long)sz, short_dig, mt);
    }
  }
  return obj_end;
}

static const char *ls_find_obj_end(const char *p) {
  int depth = 0;
  bool in_str = false;
  for (; *p; ++p) {
    if (*p == '"' && (p[-1] != '\\')) in_str = !in_str;
    if (in_str) continue;
    if (*p == '{') depth++;
    else if (*p == '}') {
      depth--;
      if (depth == 0) return p + 1;
    }
  }
  return p;
}

static int cmd_oci_ls(const char *target) {
  /* 1. OCI 1.1 directory with manifest.json */
  char man_path[640];
  snprintf(man_path, sizeof(man_path), "%s%smanifest.json", target, HOLO_SEP_STR);
  if (holo_exists(man_path)) {
    char *man = host_read_text_file(man_path);
    if (!man) return 1;
    printf("KIND  SIZE      DIGEST               MEDIA / NAME\n");
    const char *cfg = strstr(man, "\"config\"");
    if (cfg) {
      const char *ob = strchr(cfg, '{');
      if (ob) ls_print_oci_desc(target, ob, ls_find_obj_end(ob));
    }
    const char *lay = strstr(man, "\"layers\"");
    if (lay) {
      const char *arr = strchr(lay, '[');
      if (arr) {
        const char *p = arr + 1;
        while (*p && *p != ']') {
          if (*p == '{') {
            const char *end = ls_find_obj_end(p);
            ls_print_oci_desc(target, p, end);
            p = end;
          } else {
            ++p;
          }
        }
      }
    }
    free(man);
    return 0;
  }

  /* 2. Raw flat CAS store directory (<target>/blobs/sha512) */
  char sha_dir[640];
  snprintf(sha_dir, sizeof(sha_dir), "%s%sblobs%ssha512", target, HOLO_SEP_STR, HOLO_SEP_STR);
  if (holo_exists(sha_dir)) {
    printf("KIND  SIZE      DIGEST\n");
#if defined(_WIN32)
    char pat[704];
    snprintf(pat, sizeof(pat), "%s\\*", sha_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        char fp[768];
        snprintf(fp, sizeof(fp), "%s\\%s", sha_dir, fd.cFileName);
        uint8_t k = oci_detect_kind_file(fp);
        long sz = oci_file_size(fp);
        printf("%-4s  %-8ld  sha512:%.16s...\n", oci_kind_str(k), sz, fd.cFileName);
      } while (FindNextFileA(h, &fd));
      FindClose(h);
    }
#else
    DIR *d = opendir(sha_dir);
    if (d) {
      struct dirent *ent;
      while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char fp[768];
        snprintf(fp, sizeof(fp), "%s/%s", sha_dir, ent->d_name);
        uint8_t k = oci_detect_kind_file(fp);
        long sz = oci_file_size(fp);
        printf("%-4s  %-8ld  sha512:%.16s...\n", oci_kind_str(k), sz, ent->d_name);
      }
      closedir(d);
    }
#endif
    return 0;
  }

  /* 3. Single `.b8g` Volume or binary index file */
  FILE *f = fopen(target, "rb");
  if (!f) {
    fprintf(stderr, "b8g-ls: cannot open %s\n", target);
    return 1;
  }
  b8g_slab_hdr_t hdr;
  if (fread(&hdr, sizeof(hdr), 1u, f) != 1u ||
      hdr.magic != (uint64_t)B8G_VTABLE_MAGIC_V3 || hdr.version != 3u) {
    fclose(f);
    fprintf(stderr, "b8g-ls: '%s' is not an OCI dir, CAS store, or .b8g Volume\n", target);
    return 1;
  }
  if (hdr.total_bytes > 0u) {
    printf("KIND  SIZE      OFFSET    NAME\n");
    for (uint64_t i = 0; i < hdr.count; ++i) {
      b8g_slab_entry_t e;
      if (fread(&e, sizeof(e), 1u, f) != 1u) break;
      printf("%-4s  %-8llu  0x%06llx  %s\n",
             oci_kind_str(e.kind), (unsigned long long)e.blob_len,
             (unsigned long long)e.blob_off, e.name);
    }
  } else {
    printf("KIND  SIZE      DIGEST               KEY_HASH64\n");
    for (uint64_t i = 0; i < hdr.count; ++i) {
      holo_bin_idx_entry_t e;
      if (fread(&e, sizeof(e), 1u, f) != 1u) break;
      printf("%-4s  %-8llu  sha512:%.12s  0x%016llx\n",
             "exe", (unsigned long long)e.blob_size, e.sha512_hex,
             (unsigned long long)e.key_hash64);
    }
  }
  fclose(f);
  return 0;
}
