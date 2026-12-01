/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/vt-bridge.mts
 *
 * Zero-Node native `xterm` / `xterm.js` replacement inside `b8g/display/sectium`.
 *
 * Parses raw VT100/VT220/CSI/OSC byte streams from unmodified legacy TUIs
 * (`agy`, `vim`, `btop`, serial consoles) into a cell grid, answers the 6
 * standard startup capability probes on stdin (`STREAM_PULL`) with zero
 * `terminfo` DB, and projects directly to our declarative `<b8g-surface>` model.
 */
import { createMetaDisplay, type DisplayModeName, type RenderedDisplay } from './display-tag.mts';

export interface VtBridgeOptions {
  readonly cols?: number;
  readonly rows?: number;
  readonly theme?: 'dark' | 'light';
}

export interface VtFeedResult {
  readonly replies: string[];
  readonly altScreen: boolean;
  readonly kittyKkpFlags: number;
}

export interface VtBridge {
  readonly cols: number;
  readonly rows: number;
  feed(chunk: string): VtFeedResult;
  lines(): string[];
  renderSurface(hostMaxMode?: DisplayModeName, title?: string): RenderedDisplay;
}

export function createVtBridge(opts: VtBridgeOptions = {}): VtBridge {
  const cols = opts.cols ?? 80;
  const rows = opts.rows ?? 25;
  const bgRgb = opts.theme === 'light' ? 'rgb:f8f8/f8f8/f8f8' : 'rgb:1111/1414/1818';

  const blankRow = (): string[] => Array.from({ length: cols }, () => ' ');
  let grid: string[][] = Array.from({ length: rows }, blankRow);
  let row = 0;
  let col = 0;
  let altScreen = false;
  let kittyKkpFlags = 0;

  const clearAll = (): void => {
    grid = Array.from({ length: rows }, blankRow);
    row = 0;
    col = 0;
  };

  const putChar = (ch: string): void => {
    if (ch === '\r') { col = 0; return; }
    if (ch === '\n') {
      row++;
      col = 0;
      if (row >= rows) {
        grid.shift();
        grid.push(blankRow());
        row = rows - 1;
      }
      return;
    }
    if (ch === '\b') { if (col > 0) col--; return; }
    if (col >= cols) { col = 0; row = Math.min(rows - 1, row + 1); }
    grid[row][col] = ch;
    col++;
  };

  const handleCsi = (params: string, finalCh: string, replies: string[]): void => {
    if (finalCh === 'c' && (params === '' || params === '0')) {
      replies.push('\x1b[?62;22c'); /* DA1: VT220 + ANSI color */
      return;
    }
    if (finalCh === 'u' && params === '?') {
      replies.push(`\x1b[?${kittyKkpFlags || 5}u`); /* Kitty KKP query */
      return;
    }
    if (finalCh === 'u' && params.startsWith('>')) {
      kittyKkpFlags = Number(params.slice(1)) || 5;
      return;
    }
    if (finalCh === 'p' && params === '?2026$') {
      replies.push('\x1b[?2026;2$y'); /* Synchronized Output supported */
      return;
    }
    if (finalCh === 'p' && params === '?2027$') {
      replies.push('\x1b[?2027;2$y'); /* Grapheme Clusters supported */
      return;
    }
    if (finalCh === 'n' && params === '6') {
      replies.push(`\x1b[${row + 1};${col + 1}R`); /* DSR cursor position */
      return;
    }
    if (finalCh === 'h' && params === '?1049') { altScreen = true; clearAll(); return; }
    if (finalCh === 'l' && params === '?1049') { altScreen = false; return; }
    if (finalCh === 'J' && (params === '2' || params === '3')) { clearAll(); return; }
    if (finalCh === 'K') {
      for (let c = col; c < cols; c++) grid[row][c] = ' ';
      return;
    }
    if (finalCh === 'H' || finalCh === 'f') {
      const [rStr, cStr] = params.split(';');
      row = Math.max(0, Math.min(rows - 1, (Number(rStr) || 1) - 1));
      col = Math.max(0, Math.min(cols - 1, (Number(cStr) || 1) - 1));
    }
  };

  const feed = (chunk: string): VtFeedResult => {
    const replies: string[] = [];
    for (let i = 0; i < chunk.length; i++) {
      const ch = chunk[i];
      if (ch !== '\x1b') {
        putChar(ch);
        continue;
      }
      const next = chunk[i + 1];
      if (next === '[') {
        /* CSI sequence: ESC [ <params> <final 0x40..0x7E> */
        let j = i + 2;
        while (j < chunk.length) {
          const code = chunk.charCodeAt(j);
          if (code >= 0x40 && code <= 0x7e) break;
          j++;
        }
        if (j < chunk.length) {
          handleCsi(chunk.slice(i + 2, j), chunk[j], replies);
          i = j;
        }
      } else if (next === ']') {
        /* OSC sequence: ESC ] ... (BEL | ESC \) */
        let j = i + 2;
        while (j < chunk.length && chunk[j] !== '\x07' && !(chunk[j] === '\x1b' && chunk[j + 1] === '\\')) {
          j++;
        }
        const body = chunk.slice(i + 2, j);
        if (body === '11;?') {
          replies.push(`\x1b]11;${bgRgb}\x1b\\`); /* OSC 11 background theme */
        }
        i = chunk[j] === '\x1b' ? j + 1 : j;
      }
    }
    return { replies, altScreen, kittyKkpFlags };
  };

  const lines = (): string[] =>
    grid.map((r) => r.join('').replace(/\s+$/, '')).filter((l, idx, arr) => l.length > 0 || idx < arr.findLastIndex((x) => x.length > 0));

  const renderSurface = (hostMaxMode: DisplayModeName = 'ansi256', title = 'b8g/display/sectium VT'): RenderedDisplay => {
    const visible = lines();
    const textNodes = (visible.length ? visible : ['(empty)'])
      .map((l) => `<b8g-text>${l.replace(/</g, '&lt;')}</b8g-text>`)
      .join('\n');
    const session = createMetaDisplay(hostMaxMode);
    return session.render`<b8g-surface mode="${hostMaxMode}"><b8g-box title="${title}" width="${Math.min(cols + 4, 84)}">${textNodes}</b8g-box></b8g-surface>`;
  };

  return { cols, rows, feed, lines, renderSurface };
}
