/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/github-runner/remote-hil-display.mts
 *
 * Zero-Node Pure ES/V8 Remote Hardware-in-the-Loop (HIL) Display Streamer.
 * Encodes live CI runner frames (console lines, Kitty RGBA banners, `<html-display>`
 * snapshots, and `b8g_klog_t` failure rings) as opaque NDJSON 7-Tuple frames for
 * `\\.\pipe\b8g-hil-display` / `/tmp/b8g-hil-display.sock` / WebStream (0 HTTP IPC).
 */
import { createVtBridge } from '../../interface/display/sectium-display/vt-bridge.mts';
import type { DisplayModeName } from '../../interface/display/sectium-display/display-tag.mts';

export interface HilFrame {
  readonly seq: number;
  readonly tsMs: number;
  readonly channel: 'display' | 'command' | 'klog';
  readonly jobId: string;
  readonly mode: DisplayModeName;
  readonly payload: string;
}

export interface RemoteHilSession {
  readonly jobId: string;
  readonly mode: DisplayModeName;
  readonly frames: HilFrame[];
  emitConsole(text: string): HilFrame;
  emitKlog(event: string): HilFrame;
  renderSnapshot(title?: string): string;
  toNdjson(): string;
}

export function createRemoteHilSession(
  jobId: string,
  mode: DisplayModeName = 'kitty',
): RemoteHilSession {
  const vt = createVtBridge({ cols: 76, rows: 16, theme: 'dark' });
  const frames: HilFrame[] = [];
  const t0 = performance.now();
  let seq = 0;

  return {
    jobId,
    mode,
    frames,
    emitConsole(text: string): HilFrame {
      vt.feed(text);
      const f: HilFrame = {
        seq: ++seq,
        tsMs: Number((performance.now() - t0).toFixed(2)),
        channel: 'display',
        jobId,
        mode,
        payload: text,
      };
      frames.push(f);
      return f;
    },
    emitKlog(event: string): HilFrame {
      const f: HilFrame = {
        seq: ++seq,
        tsMs: Number((performance.now() - t0).toFixed(2)),
        channel: 'klog',
        jobId,
        mode,
        payload: event,
      };
      frames.push(f);
      return f;
    },
    renderSnapshot(title = `Remote HIL CI :: ${jobId} (b8g/display/sectium)`): string {
      return vt.renderSurface(mode, title).output;
    },
    toNdjson(): string {
      return frames.map((f) => JSON.stringify(f)).join('\n');
    },
  };
}
