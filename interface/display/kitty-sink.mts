/**
 * @file interface/display/kitty-sink.mts
 * @description Zero-Node Kitty Terminal Graphics Protocol & ANSI Truecolor Half-Block Sink.
 *
 * Implements:
 *   - Kitty Graphics Protocol (APC `\x1b_G...\x1b\\`, 4096-byte base64 chunking)
 *     for raw RGBA8888 (`f=32`) and direct PNG pass-through (`f=100`).
 *   - Compact ANSI 24-bit truecolor half-block (`▀`) fallback for legacy terminals.
 *
 * Zero `node:*` imports, zero `Buffer` dependency, strictly `erasableSyntaxOnly: true`.
 * Runs identically in Browser, Workers, Deno, Bun, Node.js, and `b8g-es`.
 */

export type KittyFormat = 'png' | 'rgba';

export interface KittyRenderOptions {
  /** Target terminal columns to occupy (optional; lets terminal scale cleanly). */
  readonly cols?: number;
  /** Target terminal rows to occupy (optional; leaves room for status bar). */
  readonly rows?: number;
  /** Placement image ID for flicker-free replacement in live mode (default 1). */
  readonly imageId?: number;
  /** Quiet level: 2 suppresses terminal OK/ERR responses (default 2). */
  readonly quiet?: 0 | 1 | 2;
  /** Wrap with cursor home + synchronized output for live streaming. */
  readonly liveFrame?: boolean;
  /** Optional status line printed below the image. */
  readonly statusBar?: string;
}

const MAX_CHUNK_SIZE = 4096;
const B64_ALPHABET = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

/**
 * Pure-TS RFC 4648 base64 encoder with zero `Buffer` / `btoa` / `node:*` dependencies.
 */
export function bytesToBase64(bytes: Uint8Array): string {
  const len = bytes.length;
  if (len === 0) return '';

  const chunks: string[] = [];
  let out = '';
  let i = 0;

  for (; i + 2 < len; i += 3) {
    const triplet = (bytes[i] << 16) | (bytes[i + 1] << 8) | bytes[i + 2];
    out +=
      B64_ALPHABET[(triplet >> 18) & 0x3f] +
      B64_ALPHABET[(triplet >> 12) & 0x3f] +
      B64_ALPHABET[(triplet >> 6) & 0x3f] +
      B64_ALPHABET[triplet & 0x3f];

    if (out.length >= 16384) {
      chunks.push(out);
      out = '';
    }
  }

  const rem = len - i;
  if (rem === 1) {
    const b0 = bytes[i];
    out += B64_ALPHABET[(b0 >> 2) & 0x3f] + B64_ALPHABET[(b0 << 4) & 0x3f] + '==';
  } else if (rem === 2) {
    const pair = (bytes[i] << 8) | bytes[i + 1];
    out +=
      B64_ALPHABET[(pair >> 10) & 0x3f] +
      B64_ALPHABET[(pair >> 4) & 0x3f] +
      B64_ALPHABET[(pair << 2) & 0x3f] +
      '=';
  }

  if (out.length > 0) {
    chunks.push(out);
  }
  return chunks.length === 1 ? chunks[0] : chunks.join('');
}

function emitKittyChunked(
  headerParams: string,
  payloadBase64: string,
  opts: KittyRenderOptions,
): string {
  const parts: string[] = [];

  if (opts.liveFrame) {
    parts.push('\x1b[?2026h\x1b[H');
  }

  const totalLen = payloadBase64.length;
  if (totalLen <= MAX_CHUNK_SIZE) {
    parts.push(`\x1b_G${headerParams},m=0;${payloadBase64}\x1b\\`);
  } else {
    let offset = 0;
    let first = true;
    while (offset < totalLen) {
      const end = Math.min(offset + MAX_CHUNK_SIZE, totalLen);
      const more = end < totalLen ? 1 : 0;
      const chunk = payloadBase64.slice(offset, end);
      if (first) {
        parts.push(`\x1b_G${headerParams},m=${more};${chunk}\x1b\\`);
        first = false;
      } else {
        parts.push(`\x1b_Gm=${more};${chunk}\x1b\\`);
      }
      offset = end;
    }
  }

  if (opts.statusBar) {
    const cols = opts.cols ?? 80;
    const bar = opts.statusBar.slice(0, cols).padEnd(cols, ' ');
    if (opts.rows && opts.liveFrame) {
      parts.push(`\x1b[${Math.floor(opts.rows) + 1};1H`);
    } else {
      parts.push('\n');
    }
    parts.push(`\x1b[48;2;18;22;30m\x1b[38;2;120;255;180m${bar}\x1b[0m`);
  }

  if (opts.liveFrame) {
    parts.push('\x1b[?2026l');
  }

  return parts.join('');
}

/**
 * Emits a Kitty Graphics Protocol frame from a raw RGBA8888 buffer (`f=32`).
 */
export function renderKittyRgba(
  rgba: Uint8Array,
  width: number,
  height: number,
  opts: KittyRenderOptions = {},
): string {
  const w = Math.max(0, Math.floor(width));
  const h = Math.max(0, Math.floor(height));
  const q = opts.quiet ?? 2;
  const id = opts.imageId ?? 1;
  const params = [`a=T`, `f=32`, `s=${w}`, `v=${h}`, `i=${id}`, `q=${q}`];
  if (opts.cols) params.push(`c=${Math.floor(opts.cols)}`);
  if (opts.rows) params.push(`r=${Math.floor(opts.rows)}`);
  return emitKittyChunked(params.join(','), bytesToBase64(rgba), opts);
}

/**
 * Emits a Kitty Graphics Protocol frame directly from a PNG buffer (`f=100`).
 */
export function renderKittyPng(pngBytes: Uint8Array, opts: KittyRenderOptions = {}): string {
  const q = opts.quiet ?? 2;
  const id = opts.imageId ?? 1;
  const params = [`a=T`, `f=100`, `i=${id}`, `q=${q}`];
  if (opts.cols) params.push(`c=${Math.floor(opts.cols)}`);
  if (opts.rows) params.push(`r=${Math.floor(opts.rows)}`);
  return emitKittyChunked(params.join(','), bytesToBase64(pngBytes), opts);
}

/**
 * Clears all Kitty Graphics Protocol images currently displayed in the terminal.
 */
export function clearKittyImages(): string {
  return '\x1b_Ga=d,d=A,q=2\x1b\\';
}

function samplePremulRgb(rgba: Uint8Array, idx: number): number {
  const a = rgba[idx + 3] ?? 255;
  if (a === 0) return 0;
  const r = rgba[idx] ?? 0;
  const g = rgba[idx + 1] ?? 0;
  const b = rgba[idx + 2] ?? 0;
  if (a === 255) return (r << 16) | (g << 8) | b;
  const pr = ((r * a + 127) / 255) | 0;
  const pg = ((g * a + 127) / 255) | 0;
  const pb = ((b * a + 127) / 255) | 0;
  return (pr << 16) | (pg << 8) | pb;
}

/**
 * Compact 24-bit ANSI truecolor half-block (`▀`) fallback renderer for terminals
 * without Kitty Graphics Protocol support. Packs 2 vertical pixels per terminal row
 * and elides redundant SGR color escapes across adjacent cells.
 */
export function renderAnsiHalfBlock(rgba: Uint8Array, width: number, height: number): string {
  const w = Math.max(0, Math.floor(width));
  const h = Math.max(0, Math.floor(height));
  if (w === 0 || h === 0) return '';

  const rows: string[] = [];
  for (let y = 0; y < h; y += 2) {
    let line = '';
    let prevFg = -1;
    let prevBg = -1;
    const hasBottom = y + 1 < h;

    for (let x = 0; x < w; x++) {
      const topIdx = (y * w + x) * 4;
      const fg = samplePremulRgb(rgba, topIdx);
      const bg = hasBottom ? samplePremulRgb(rgba, ((y + 1) * w + x) * 4) : 0;

      if (fg !== prevFg) {
        line += `\x1b[38;2;${(fg >> 16) & 0xff};${(fg >> 8) & 0xff};${fg & 0xff}m`;
        prevFg = fg;
      }
      if (bg !== prevBg) {
        line += `\x1b[48;2;${(bg >> 16) & 0xff};${(bg >> 8) & 0xff};${bg & 0xff}m`;
        prevBg = bg;
      }
      line += '\u2580';
    }

    line += '\x1b[0m';
    rows.push(line);
  }

  return rows.join('\n');
}
