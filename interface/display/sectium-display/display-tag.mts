/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/display-tag.mts
 *
 * Zero-Node StealifyLang `display\`<b8g-surface>...\`` browser-context & terminal
 * meta-display renderer for `b8g/display/sectium`.
 *
 * ONE declarative HTML5 `<b8g-*>` template (like React + Ink + Skia/VirtIO unified,
 * with zero React/JSX/DOM dependencies) renders identically across all 6 modes:
 *   - `vt100` / `vt220` / `ansi256`: terminal boxes, SGR text, 24-bit half-block canvas
 *   - `kitty`: terminal layout + Kitty Graphics Protocol RGBA (`f=32`) + KKP input
 *   - `skia2d` / `vmm-virtio`: native HTML5 `<b8g-*>` browser context + surface descriptors
 */
import { renderAnsiHalfBlock, renderKittyRgba } from '../kitty-sink.mts';
import {
  displayCapMask,
  displayInputKind,
  MODE_ANSI256,
  MODE_KITTY,
  MODE_SKIA_2D,
  MODE_VMM_VIRTIO,
  MODE_VT100,
  MODE_VT220,
  negotiateDisplayMode,
} from './sectium-display.mts';

export type DisplayModeName = 'vt100' | 'vt220' | 'ansi256' | 'kitty' | 'skia2d' | 'vmm-virtio';

const MODE_BY_NAME: Record<DisplayModeName, number> = {
  vt100: MODE_VT100,
  vt220: MODE_VT220,
  ansi256: MODE_ANSI256,
  kitty: MODE_KITTY,
  skia2d: MODE_SKIA_2D,
  'vmm-virtio': MODE_VMM_VIRTIO,
};

const NAME_BY_MODE: readonly DisplayModeName[] = [
  'vt100', 'vt220', 'ansi256', 'kitty', 'skia2d', 'vmm-virtio',
];

const INPUT_NAMES = ['tty-bytes', 'kitty-kkp', 'pointer-dom', 'virtio-evdev'] as const;

export interface B8gNode {
  readonly tag: string;
  readonly attrs: Record<string, string>;
  readonly text: string;
  readonly children: B8gNode[];
  readonly pixels?: Uint8Array;
}

export interface RenderedDisplay {
  readonly requestedMode: DisplayModeName;
  readonly activeMode: DisplayModeName;
  readonly inputProtocol: (typeof INPUT_NAMES)[number];
  readonly target: 'terminal' | 'browser-context';
  readonly output: string;
  readonly tree: B8gNode[];
}

export interface MetaDisplaySession {
  readonly hostMaxMode: DisplayModeName;
  activeMode: DisplayModeName;
  switchMode(requested: DisplayModeName): DisplayModeName;
  render(strings: TemplateStringsArray, ...values: unknown[]): RenderedDisplay;
}

/** Tiny zero-dependency HTML5 `<b8g-*>` tag parser (supports self-closing & nested tags). */
function parseB8gMarkup(markup: string, pixelSlots: Map<string, Uint8Array>): B8gNode[] {
  const root: B8gNode = { tag: '#root', attrs: {}, text: '', children: [] };
  const stack: B8gNode[] = [root];
  const tokenRe = /<(\/)?([a-zA-Z0-9-]+)([^>]*)>|([^<]+)/g;
  let m: RegExpExecArray | null;

  while ((m = tokenRe.exec(markup)) !== null) {
    const [, closing, tag, attrStr, text] = m;
    if (text !== undefined) {
      const cleaned = text.replace(/\s+/g, ' ').trim();
      if (cleaned && stack.length > 1) {
        const cur = stack[stack.length - 1];
        (cur as { text: string }).text = cur.text ? `${cur.text} ${cleaned}` : cleaned;
      }
      continue;
    }
    if (closing) {
      if (stack.length > 1) stack.pop();
      continue;
    }
    const selfClose = attrStr.trim().endsWith('/');
    const attrs: Record<string, string> = {};
    const attrRe = /([a-zA-Z0-9_-]+)(?:="([^"]*)"|='([^']*)')?/g;
    let am: RegExpExecArray | null;
    while ((am = attrRe.exec(attrStr.replace(/\/\s*$/, ''))) !== null) {
      attrs[am[1]] = am[2] ?? am[3] ?? 'true';
    }
    const pxKey = attrs.pixels;
    const node: B8gNode = {
      tag: tag.toLowerCase(),
      attrs,
      text: '',
      children: [],
      ...(pxKey && pixelSlots.has(pxKey) ? { pixels: pixelSlots.get(pxKey) } : {}),
    };
    stack[stack.length - 1].children.push(node);
    if (!selfClose) stack.push(node);
  }
  return root.children;
}

function renderNodeTerminal(node: B8gNode, mode: DisplayModeName, indent = ''): string[] {
  const ascii = mode === 'vt100';
  const lines: string[] = [];
  const t = node.tag.replace(/^(html|oci)-/, 'b8g-');

  if (t === 'b8g-surface' || t === 'b8g-display') {
    for (const c of node.children) lines.push(...renderNodeTerminal(c, mode, indent));
    return lines;
  }
  if (t === 'b8g-box') {
    const title = node.attrs.title ? ` ${node.attrs.title} ` : '';
    const w = Math.max(36, Number(node.attrs.width ?? 52));
    const h = ascii ? '-' : '─';
    const v = ascii ? '|' : '│';
    const tl = ascii ? '+' : '┌', tr = ascii ? '+' : '┐';
    const bl = ascii ? '+' : '└', br = ascii ? '+' : '┘';
    const bar = Math.max(2, w - 2 - title.length);
    lines.push(`${indent}${tl}${h}${title}${h.repeat(bar - 1)}${tr}`);
    for (const c of node.children) {
      for (const cl of renderNodeTerminal(c, mode, '')) {
        lines.push(`${indent}${v} ${cl}`);
      }
    }
    lines.push(`${indent}${bl}${h.repeat(w - 2)}${br}`);
    return lines;
  }
  if (t === 'b8g-text') {
    const bold = node.attrs.bold && mode !== 'vt100';
    const prefix = bold ? '\x1b[1m' : '';
    const suffix = bold ? '\x1b[0m' : '';
    lines.push(`${indent}${prefix}${node.text}${suffix}`);
    return lines;
  }
  if (t === 'b8g-canvas') {
    const w = Number(node.attrs.width ?? 16);
    const h = Number(node.attrs.height ?? 8);
    if (node.pixels && mode === 'kitty') {
      lines.push(renderKittyRgba(node.pixels, w, h, { imageId: 1 }));
    } else if (node.pixels && mode === 'ansi256') {
      lines.push(...renderAnsiHalfBlock(node.pixels, w, h).split('\n'));
    } else {
      lines.push(`${indent}[canvas ${w}x${h} mode=${mode}]`);
    }
    return lines;
  }
  if (t === 'b8g-viewport') {
    const ref = node.attrs['oci-ref'] ?? node.attrs.ref ?? 'b8g/display/sectium';
    const backend = node.attrs.backend ?? mode;
    lines.push(`${indent}[viewport backend=${backend} ref=${ref} active=${mode}]`);
    return lines;
  }
  if (node.text) lines.push(`${indent}${node.text}`);
  for (const c of node.children) lines.push(...renderNodeTerminal(c, mode, indent + '  '));
  return lines;
}

function renderNodeHtml(node: B8gNode, activeMode: DisplayModeName, indent = ''): string {
  const attrs = Object.entries(node.attrs)
    .filter(([k]) => k !== 'pixels')
    .map(([k, v]) => (v === 'true' ? k : `${k}="${v}"`));
  if (node.tag === 'b8g-surface') attrs.push(`data-active-mode="${activeMode}"`);
  if (node.pixels) attrs.push(`data-rgba-bytes="${node.pixels.byteLength}"`);
  const open = attrs.length ? `<${node.tag} ${attrs.join(' ')}>` : `<${node.tag}>`;
  if (node.children.length === 0 && !node.text) return `${indent}${open}</${node.tag}>`;
  if (node.children.length === 0) return `${indent}${open}${node.text}</${node.tag}>`;
  const inner = node.children.map((c) => renderNodeHtml(c, activeMode, indent + '  ')).join('\n');
  return `${indent}${open}\n${inner}\n${indent}</${node.tag}>`;
}

export function createMetaDisplay(hostMaxMode: DisplayModeName = 'vmm-virtio'): MetaDisplaySession {
  const hostCap = MODE_BY_NAME[hostMaxMode];
  let active: DisplayModeName = hostMaxMode;

  const switchMode = (requested: DisplayModeName): DisplayModeName => {
    const resolved = negotiateDisplayMode(MODE_BY_NAME[requested], hostCap);
    active = NAME_BY_MODE[resolved];
    return active;
  };

  const render = (strings: TemplateStringsArray, ...values: unknown[]): RenderedDisplay => {
    const pixelSlots = new Map<string, Uint8Array>();
    let markup = '';
    for (let i = 0; i < strings.length; i++) {
      markup += strings[i];
      if (i < values.length) {
        const v = values[i];
        if (v instanceof Uint8Array) {
          const key = `__px_${i}`;
          pixelSlots.set(key, v);
          markup += `"${key}"`;
        } else {
          markup += String(v);
        }
      }
    }

    const tree = parseB8gMarkup(markup, pixelSlots);
    const rootTag = tree[0]?.tag;
    const surfaceMode =
      rootTag === 'html-display' || rootTag === 'oci-display' || rootTag === 'b8g-surface'
        ? tree[0].attrs.mode
        : undefined;
    const requested: DisplayModeName =
      surfaceMode && surfaceMode in MODE_BY_NAME ? (surfaceMode as DisplayModeName) : active;
    const resolvedMode = switchMode(requested);
    const isBrowser = resolvedMode === 'skia2d' || resolvedMode === 'vmm-virtio';
    const output = isBrowser
      ? tree.map((n) => renderNodeHtml(n, resolvedMode)).join('\n')
      : tree.flatMap((n) => renderNodeTerminal(n, resolvedMode)).join('\n');

    return {
      requestedMode: requested,
      activeMode: resolvedMode,
      inputProtocol: INPUT_NAMES[displayInputKind(MODE_BY_NAME[resolvedMode])],
      target: isBrowser ? 'browser-context' : 'terminal',
      output,
      tree,
    };
  };

  return {
    hostMaxMode,
    get activeMode() { return active; },
    set activeMode(m: DisplayModeName) { switchMode(m); },
    switchMode,
    render,
  };
}

/** Zero-terminfo capability reflection: maps any legacy TERM string (or B8G peer tag) to a mode. */
export function modeFromTerm(term: string | undefined): DisplayModeName {
  const t = (term ?? '').toLowerCase();
  if (t.includes('virtio') || t.includes('b8g-vmm')) return 'vmm-virtio';
  if (t.includes('sectium') || t.includes('skia')) return 'skia2d';
  if (t.includes('kitty')) return 'kitty';
  if (t.includes('256color') || t.includes('truecolor') || t.includes('xterm')) return 'ansi256';
  if (t.includes('vt220')) return 'vt220';
  return 'vt100';
}

/** Reflect numeric capability bitmask for a mode name (bit0=VT100 .. bit5=VIRTIO_GPU). */
export function capabilitiesOf(mode: DisplayModeName): number {
  return displayCapMask(MODE_BY_NAME[mode]);
}

/** Standalone declarative `display\`<b8g-surface>...\`` tagged template. */
export function display(strings: TemplateStringsArray, ...values: unknown[]): RenderedDisplay {
  return createMetaDisplay('vmm-virtio').render(strings, ...values);
}
