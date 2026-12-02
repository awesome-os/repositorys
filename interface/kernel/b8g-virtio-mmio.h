/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * interface/kernel/b8g-virtio-mmio.h
 *
 * Freestanding C11 OASIS VirtIO-MMIO v2 (`virtio-blk`, DeviceID=2) Transport
 * for `whp-linux.c` / `whp-linux.dll` (Firecracker-style zero-PCI, zero-ACPI).
 *
 * Maps a 4 KB MMIO window at `B8G_VIRTIO_MMIO_BASE` (0xD0000000):
 *   Kernel cmdline: `virtio_mmio.device=4K@0xd0000000:5`
 *   Maps directly onto `B8G_SI_OP_CAS_FETCH` / `B8G_ARENA_V1` sector I/O.
 */
#pragma once
#include <stdint.h>
#include <string.h>

#define B8G_VIRTIO_MMIO_BASE 0xD0000000ull
#define B8G_VIRTIO_MMIO_SIZE 0x1000ull

#define B8G_VIRTIO_MAGIC     0x74726976u /* "virt" */
#define B8G_VIRTIO_VERSION   2u
#define B8G_VIRTIO_DEV_BLK   2u
#define B8G_VIRTIO_VENDOR    0x42384700u /* "B8G\0" */

#define B8G_VRING_DESC_F_NEXT  1u
#define B8G_VRING_DESC_F_WRITE 2u

#define B8G_VIRTIO_BLK_T_IN    0u
#define B8G_VIRTIO_BLK_T_OUT   1u
#define B8G_VIRTIO_BLK_S_OK    0u
#define B8G_VIRTIO_BLK_S_IOERR 1u

typedef struct {
  uint64_t addr;
  uint32_t len;
  uint16_t flags;
  uint16_t next;
} b8g_vring_desc_t;

typedef struct {
  uint32_t type;
  uint32_t reserved;
  uint64_t sector;
} b8g_virtio_blk_req_t;

typedef struct {
  uint8_t *disk;
  uint64_t disk_bytes;
  uint32_t dev_features_sel;
  uint32_t drv_features_sel;
  uint32_t drv_features[2];
  uint32_t queue_sel;
  uint32_t queue_num;
  uint32_t queue_ready;
  uint32_t interrupt_status;
  uint32_t status;
  uint64_t queue_desc;
  uint64_t queue_driver;
  uint64_t queue_device;
  uint16_t last_avail_idx;
  uint32_t completed_reqs;
} b8g_virtio_blk_mmio_t;

static inline void b8g_virtio_blk_init(b8g_virtio_blk_mmio_t *v, uint8_t *disk, uint64_t bytes) {
  memset(v, 0, sizeof(*v));
  v->disk = disk;
  v->disk_bytes = bytes;
  v->queue_num = 256u;
}

static inline void b8g_virtio_blk_process_queue(b8g_virtio_blk_mmio_t *v,
                                                uint8_t *ram, uint64_t ram_size) {
  if (!v->queue_ready || !v->disk || v->queue_num == 0u) return;
  if (v->queue_desc + (uint64_t)v->queue_num * 16ull > ram_size) return;
  if (v->queue_driver + 6ull + (uint64_t)v->queue_num * 2ull > ram_size) return;
  if (v->queue_device + 6ull + (uint64_t)v->queue_num * 8ull > ram_size) return;

  const b8g_vring_desc_t *descs = (const b8g_vring_desc_t *)(ram + v->queue_desc);
  uint16_t avail_idx = 0;
  memcpy(&avail_idx, ram + v->queue_driver + 2u, 2u);

  while (v->last_avail_idx != avail_idx) {
    uint16_t slot = (uint16_t)(v->last_avail_idx % v->queue_num);
    uint16_t head = 0;
    memcpy(&head, ram + v->queue_driver + 4u + (uint64_t)slot * 2ull, 2u);
    v->last_avail_idx++;

    uint8_t status_byte = B8G_VIRTIO_BLK_S_IOERR;
    uint32_t written_len = 1u;

    if (head < v->queue_num && (descs[head].flags & B8G_VRING_DESC_F_NEXT) != 0u) {
      b8g_virtio_blk_req_t req;
      memset(&req, 0, sizeof(req));
      if (descs[head].addr + sizeof(req) <= ram_size) {
        memcpy(&req, ram + descs[head].addr, sizeof(req));
      }
      uint16_t d1 = descs[head].next;
      if (d1 < v->queue_num && (descs[d1].flags & B8G_VRING_DESC_F_NEXT) != 0u) {
        uint16_t d2 = descs[d1].next;
        uint64_t disk_off = req.sector * 512ull;
        uint32_t dlen = descs[d1].len;
        if (d2 < v->queue_num &&
            descs[d1].addr + dlen <= ram_size &&
            disk_off + dlen <= v->disk_bytes) {
          if (req.type == B8G_VIRTIO_BLK_T_IN) {
            memcpy(ram + descs[d1].addr, v->disk + disk_off, dlen);
            written_len = dlen + 1u;
            status_byte = B8G_VIRTIO_BLK_S_OK;
          } else if (req.type == B8G_VIRTIO_BLK_T_OUT) {
            memcpy(v->disk + disk_off, ram + descs[d1].addr, dlen);
            status_byte = B8G_VIRTIO_BLK_S_OK;
          }
          if (descs[d2].addr + 1ull <= ram_size) {
            ram[descs[d2].addr] = status_byte;
          }
        }
      }
    }

    uint16_t used_idx = 0;
    memcpy(&used_idx, ram + v->queue_device + 2u, 2u);
    uint16_t uslot = (uint16_t)(used_idx % v->queue_num);
    uint32_t elem[2] = { (uint32_t)head, written_len };
    memcpy(ram + v->queue_device + 4u + (uint64_t)uslot * 8ull, elem, 8u);
    used_idx++;
    memcpy(ram + v->queue_device + 2u, &used_idx, 2u);
    v->interrupt_status |= 1u;
    v->completed_reqs++;
  }
}

static inline uint32_t b8g_virtio_mmio_read32(const b8g_virtio_blk_mmio_t *v, uint32_t off) {
  uint64_t sectors = v->disk_bytes / 512ull;
  switch (off) {
    case 0x000u: return B8G_VIRTIO_MAGIC;
    case 0x004u: return B8G_VIRTIO_VERSION;
    case 0x008u: return B8G_VIRTIO_DEV_BLK;
    case 0x00Cu: return B8G_VIRTIO_VENDOR;
    case 0x010u: return (v->dev_features_sel == 1u) ? 1u : 0u; /* VIRTIO_F_VERSION_1 */
    case 0x034u: return 256u; /* QueueNumMax */
    case 0x044u: return v->queue_ready;
    case 0x060u: return v->interrupt_status;
    case 0x070u: return v->status;
    case 0x0FCu: return 0u; /* ConfigGeneration */
    case 0x100u: return (uint32_t)(sectors & 0xFFFFFFFFull);
    case 0x104u: return (uint32_t)((sectors >> 32) & 0xFFFFFFFFull);
    default: return 0u;
  }
}

static inline void b8g_virtio_mmio_write32(b8g_virtio_blk_mmio_t *v, uint32_t off, uint32_t val,
                                           uint8_t *ram, uint64_t ram_size) {
  switch (off) {
    case 0x014u: v->dev_features_sel = val; break;
    case 0x020u: if (v->drv_features_sel < 2u) v->drv_features[v->drv_features_sel] = val; break;
    case 0x024u: v->drv_features_sel = val; break;
    case 0x030u: v->queue_sel = val; break;
    case 0x038u: v->queue_num = (val > 256u) ? 256u : val; break;
    case 0x044u: v->queue_ready = val & 1u; break;
    case 0x050u: b8g_virtio_blk_process_queue(v, ram, ram_size); break;
    case 0x064u: v->interrupt_status &= ~val; break;
    case 0x070u:
      v->status = val;
      if (val == 0u) { v->queue_ready = 0u; v->last_avail_idx = 0u; v->interrupt_status = 0u; }
      break;
    case 0x080u: v->queue_desc = (v->queue_desc & 0xFFFFFFFF00000000ull) | (uint64_t)val; break;
    case 0x084u: v->queue_desc = (v->queue_desc & 0x00000000FFFFFFFFull) | ((uint64_t)val << 32); break;
    case 0x090u: v->queue_driver = (v->queue_driver & 0xFFFFFFFF00000000ull) | (uint64_t)val; break;
    case 0x094u: v->queue_driver = (v->queue_driver & 0x00000000FFFFFFFFull) | ((uint64_t)val << 32); break;
    case 0x0A0u: v->queue_device = (v->queue_device & 0xFFFFFFFF00000000ull) | (uint64_t)val; break;
    case 0x0A4u: v->queue_device = (v->queue_device & 0x00000000FFFFFFFFull) | ((uint64_t)val << 32); break;
    default: break;
  }
}

/* Self-contained unit proof verifying MMIO magic/capacity + real virtq sector read */
static inline int b8g_virtio_blk_selftest(void) {
  static uint8_t disk[4096];
  static uint8_t ram[65536];
  memset(disk, 0, sizeof(disk));
  memset(ram, 0, sizeof(ram));
  memcpy(disk + 512, "AWESOME-OS-VIRTIO-BLK-SECTOR-1-OK", 34u);

  b8g_virtio_blk_mmio_t v;
  b8g_virtio_blk_init(&v, disk, sizeof(disk));
  if (b8g_virtio_mmio_read32(&v, 0x000u) != B8G_VIRTIO_MAGIC) return 0;
  if (b8g_virtio_mmio_read32(&v, 0x008u) != B8G_VIRTIO_DEV_BLK) return 0;
  if (b8g_virtio_mmio_read32(&v, 0x100u) != 8u) return 0; /* 4096 / 512 = 8 sectors */

  b8g_virtio_mmio_write32(&v, 0x038u, 16u, ram, sizeof(ram));
  b8g_virtio_mmio_write32(&v, 0x080u, 0x1000u, ram, sizeof(ram));
  b8g_virtio_mmio_write32(&v, 0x090u, 0x2000u, ram, sizeof(ram));
  b8g_virtio_mmio_write32(&v, 0x0A0u, 0x3000u, ram, sizeof(ram));
  b8g_virtio_mmio_write32(&v, 0x044u, 1u, ram, sizeof(ram));

  /* Build 3-descriptor chain at 0x1000: req(0x4000) -> data(0x5000) -> status(0x6000) */
  b8g_virtio_blk_req_t req = { B8G_VIRTIO_BLK_T_IN, 0u, 1ull };
  memcpy(ram + 0x4000u, &req, sizeof(req));
  b8g_vring_desc_t d[3] = {
    { 0x4000ull, (uint32_t)sizeof(req), B8G_VRING_DESC_F_NEXT, 1u },
    { 0x5000ull, 512u, B8G_VRING_DESC_F_NEXT | B8G_VRING_DESC_F_WRITE, 2u },
    { 0x6000ull, 1u, B8G_VRING_DESC_F_WRITE, 0u }
  };
  memcpy(ram + 0x1000u, d, sizeof(d));
  uint16_t one = 1u, zero = 0u;
  memcpy(ram + 0x2002u, &one, 2u);  /* avail.idx = 1 */
  memcpy(ram + 0x2004u, &zero, 2u); /* avail.ring[0] = desc 0 */

  b8g_virtio_mmio_write32(&v, 0x050u, 0u, ram, sizeof(ram)); /* QueueNotify */
  return (v.completed_reqs == 1u &&
          ram[0x6000u] == B8G_VIRTIO_BLK_S_OK &&
          memcmp(ram + 0x5000u, "AWESOME-OS-VIRTIO-BLK-SECTOR-1-OK", 33u) == 0) ? 1 : 0;
}
