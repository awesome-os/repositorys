/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/display-tag.mts
 *
 * Zero-Node StealifyLang `display\`...\`` tagged template & scriptable
 * universal meta-display router for `b8g/display/sectium`.
 *
 * Allows scripting and hot-switching across all 6 display standards
 * (VT100 -> VT220 -> ANSI256 -> Kitty -> Skia 2D -> VMM VirtIO) with
 * deterministic capability fallback (`negotiateDisplayMode`).
 */
import {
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
  'vt100',
  'vt220',
  'ansi256',
  'kitty',
  'skia2d',
  'vmm-virtio',
];

const INPUT_NAMES = ['tty-bytes', 'kitty-kkp', 'pointer-dom', 'virtio-evdev'] as const;

export interface DisplayCommand {
  readonly requestedMode: DisplayModeName;
  readonly activeMode: DisplayModeName;
  readonly inputProtocol: (typeof INPUT_NAMES)[number];
  readonly op: string;
  readonly payload: string;
}

export interface MetaDisplaySession {
  readonly hostMaxMode: DisplayModeName;
  activeMode: DisplayModeName;
  switchMode(requested: DisplayModeName): DisplayModeName;
  exec(strings: TemplateStringsArray, ...values: unknown[]): DisplayCommand[];
}

/** Parse compact line-oriented `display\`...\`` script directives. */
export function createMetaDisplay(hostMaxMode: DisplayModeName = 'vmm-virtio'): MetaDisplaySession {
  const hostCap = MODE_BY_NAME[hostMaxMode];
  let active = hostMaxMode;

  const switchMode = (requested: DisplayModeName): DisplayModeName => {
    const resolved = negotiateDisplayMode(MODE_BY_NAME[requested], hostCap);
    active = NAME_BY_MODE[resolved];
    return active;
  };

  const exec = (strings: TemplateStringsArray, ...values: unknown[]): DisplayCommand[] => {
    let raw = '';
    for (let i = 0; i < strings.length; i++) {
      raw += strings[i] + (i < values.length ? String(values[i]) : '');
    }
    const cmds: DisplayCommand[] = [];
    for (const line of raw.split(/\r?\n/)) {
      const trimmed = line.trim();
      if (!trimmed || trimmed.startsWith('#')) continue;
      if (trimmed.startsWith('mode ')) {
        const req = trimmed.slice(5).trim() as DisplayModeName;
        if (req in MODE_BY_NAME) {
          const prevReq = req;
          const next = switchMode(req);
          cmds.push({
            requestedMode: prevReq,
            activeMode: next,
            inputProtocol: INPUT_NAMES[displayInputKind(MODE_BY_NAME[next])],
            op: 'mode.switch',
            payload: next,
          });
          continue;
        }
      }
      const sp = trimmed.indexOf(' ');
      const op = sp > 0 ? trimmed.slice(0, sp) : trimmed;
      const payload = sp > 0 ? trimmed.slice(sp + 1).trim() : '';
      cmds.push({
        requestedMode: active,
        activeMode: active,
        inputProtocol: INPUT_NAMES[displayInputKind(MODE_BY_NAME[active])],
        op,
        payload,
      });
    }
    return cmds;
  };

  return {
    hostMaxMode,
    get activeMode() { return active; },
    set activeMode(m: DisplayModeName) { switchMode(m); },
    switchMode,
    exec,
  };
}

/** Standalone `display\`...\`` tagged template (defaults to full `vmm-virtio` ceiling). */
export function display(strings: TemplateStringsArray, ...values: unknown[]): DisplayCommand[] {
  return createMetaDisplay('vmm-virtio').exec(strings, ...values);
}
