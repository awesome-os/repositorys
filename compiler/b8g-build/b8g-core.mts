/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/b8g-build/b8g-core.mts
 *
 * Pure `.b8g` Volume parser (B8G_VTABLE_MAGIC_V3 = 0x42384733, 48B header,
 * 64B b8g_vol_entry_t) with recursive nested `vol` traversal.
 */
import type { u32 } from '../../interface/stealify-lang/types.mts';
import { readFileSync } from '../../interface/stealify-lang/host-node.mts';

export const B8G_VOL_MAGIC = 0x42384733n;
export const B8G_VOL_HDR_BYTES = 48;
export const B8G_VOL_ENTRY_BYTES = 64;

export interface B8gVolEntry {
  readonly path: string;
  readonly name: string;
  readonly kind: 'bin' | 'txt' | 'exe' | 'vol';
  readonly offset: number;
  readonly size: number;
  readonly bytes: Uint8Array;
}

function kindName(k: u32): 'bin' | 'txt' | 'exe' | 'vol' {
  if (k === 1) return 'txt';
  if (k === 2) return 'exe';
  if (k === 3) return 'vol';
  return 'bin';
}

export function parseB8gVolume(buf: Uint8Array, prefix = '', recursive = false): B8gVolEntry[] {
  if (buf.byteLength < B8G_VOL_HDR_BYTES) {
    throw new Error('Truncated .b8g volume (< 48 bytes)');
  }
  const dv = new DataView(buf.buffer, buf.byteOffset, buf.byteLength);
  const magic = dv.getBigUint64(0, true);
  const version = dv.getBigUint64(8, true);
  if (magic !== B8G_VOL_MAGIC || version !== 3n) {
    throw new Error(`Invalid .b8g header (magic=0x${magic.toString(16)}, ver=${version})`);
  }
  const count = Number(dv.getBigUint64(16, true));
  const out: B8gVolEntry[] = [];
  const dec = new TextDecoder('utf-8');

  for (let i = 0; i < count; i++) {
    const base = B8G_VOL_HDR_BYTES + i * B8G_VOL_ENTRY_BYTES;
    if (base + B8G_VOL_ENTRY_BYTES > buf.byteLength) break;
    const blobOff = Number(dv.getBigUint64(base + 8, true));
    const blobLen = Number(dv.getBigUint64(base + 16, true));
    let nameEnd = 0;
    while (nameEnd < 39 && buf[base + 24 + nameEnd] !== 0) nameEnd++;
    const name = dec.decode(buf.subarray(base + 24, base + 24 + nameEnd));
    const kind = kindName(buf[base + 63]);
    const bytes = buf.subarray(blobOff, Math.min(blobOff + blobLen, buf.byteLength));
    const fullPath = prefix ? `${prefix}/${name}` : name;
    out.push({ path: fullPath, name, kind, offset: blobOff, size: blobLen, bytes });

    if (recursive && kind === 'vol' && bytes.byteLength >= B8G_VOL_HDR_BYTES) {
      out.push(...parseB8gVolume(bytes, fullPath, true));
    }
  }
  return out;
}

export function loadB8gVolume(filePath: string, recursive = false): B8gVolEntry[] {
  return parseB8gVolume(readFileSync(filePath) as Uint8Array, '', recursive);
}
