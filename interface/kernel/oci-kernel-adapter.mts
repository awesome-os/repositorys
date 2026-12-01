/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/vmm/oci-kernel-adapter.mts
 *
 * Zero-Node `oci-kernel` Web/WASM Host Adapter (compatible with `pithings/unkernel`
 * `arch/wasm` + `kwemu` Linux 7.x Wasm kernels) over `B8G-SI` + `capability-matrix.mts`
 * + `b8g/display/sectium` (`oci-b8g-html`).
 *
 * Maps paravirtual host imports (`kwblk`, `kwnet`, `wland`, `tty`) onto AwesomeOs's
 * pluggable capability bundle so the exact same guest image runs on:
 *   - Web / Browser: `oci-kernel.wasm` (`unkernel.wasm` / `b8g-boot.wasm`) via OPFS + WebGPU
 *   - Native Win/Linux/Android: `interface/vmm/` (`WHP` / `KVM` + `vulkan-1.dll`, 0 JSPI, 0 V8)
 */
import {
  composeCapabilities,
  type B8gCapabilityBundle,
} from '../stealify-lang/capability-matrix.mts';
import {
  createMetaDisplay,
  type DisplayModeName,
  type RenderedDisplay,
} from '../display/sectium-display/display-tag.mts';
import { createVtBridge, type VtFeedResult } from '../display/sectium-display/vt-bridge.mts';

export interface OciKernelAdapterOptions {
  readonly rootfsRef?: string;
  readonly hostMaxMode?: DisplayModeName;
  readonly caps?: Partial<B8gCapabilityBundle>;
}

export interface OciKernelHostAdapter {
  readonly backend: 'oci-kernel-wasm';
  readonly caps: B8gCapabilityBundle;
  readonly rootfsRef: string;
  /** Paravirtual block read (`kwblk` -> `B8G_SI_OP_CAS_READ` / `caps.fs`). */
  kwblkRead(offset: number, length: number): Promise<Uint8Array>;
  /** Paravirtual block write (`kwblk` -> CoW delta on `caps.fs`). */
  kwblkWrite(offset: number, data: Uint8Array): Promise<void>;
  /** Paravirtual network packet (`kwnet` -> fail-closed `caps.net`). */
  kwnetSend(target: string, packet: Uint8Array): Promise<Uint8Array>;
  /** Guest Wayland relay frame (`wland` -> `b8g/display/sectium` `<oci-display>`). */
  wlandPresent(width: number, height: number, rgba: Uint8Array, title?: string): RenderedDisplay;
  /** Guest console output (`tty` -> native zero-xterm `vt-bridge.mts`). */
  ttyWrite(chunk: string): VtFeedResult;
  ttyRender(title?: string): RenderedDisplay;
}

export function createOciKernelAdapter(
  opts: OciKernelAdapterOptions = {},
): OciKernelHostAdapter {
  const hostMaxMode = opts.hostMaxMode ?? 'skia2d';
  const rootfsRef = opts.rootfsRef ?? 'omarchy-rootfs.ext4';
  const session = createMetaDisplay(hostMaxMode);
  const vt = createVtBridge({ cols: 80, rows: 25, theme: 'dark' });
  const caps = composeCapabilities({
    display: { hostMaxMode, present: () => {} },
    ...opts.caps,
  });

  const kwblkRead = async (offset: number, length: number): Promise<Uint8Array> => {
    const img = (await caps.fs.read(rootfsRef)) ?? new Uint8Array(0);
    const out = new Uint8Array(length);
    if (offset < img.byteLength) {
      out.set(img.subarray(offset, Math.min(offset + length, img.byteLength)));
    }
    return out;
  };

  const kwblkWrite = async (offset: number, data: Uint8Array): Promise<void> => {
    if (!caps.fs.write) throw new Error('B8G_CAP_DENIED: fs adapter is read-only');
    const prev = (await caps.fs.read(rootfsRef)) ?? new Uint8Array(0);
    const needed = Math.max(prev.byteLength, offset + data.byteLength);
    const next = new Uint8Array(needed);
    next.set(prev, 0);
    next.set(data, offset);
    await caps.fs.write(rootfsRef, next);
  };

  const kwnetSend = (target: string, packet: Uint8Array): Promise<Uint8Array> =>
    caps.net.send(target, packet);

  const wlandPresent = (
    width: number,
    height: number,
    rgba: Uint8Array,
    title = 'oci-kernel wland -> b8g/display/sectium',
  ): RenderedDisplay => {
    const frame = session.render`
      <oci-display mode="${hostMaxMode}">
        <oci-box title="${title}" width="54">
          <oci-canvas width="${width}" height="${height}" pixels=${rgba} />
          <oci-viewport backend="vmm-virtio" oci-ref="b8g/display/sectium" />
        </oci-box>
      </oci-display>
    `;
    caps.display.present(frame);
    return frame;
  };

  return {
    backend: 'oci-kernel-wasm',
    caps,
    rootfsRef,
    kwblkRead,
    kwblkWrite,
    kwnetSend,
    wlandPresent,
    ttyWrite: (chunk: string) => vt.feed(chunk),
    ttyRender: (title?: string) => vt.renderSurface(hostMaxMode, title ?? 'oci-kernel tty'),
  };
}
