/**
 * @file interface/display/uefi-tui.mts
 * @description Zero-dependency Lo-Res `80x25` / `640x480` VT100/ANSI setup & boot status
 * screen renderer for AwesomeOs B8G (`B8G_ABI_MAGIC_V3`).
 *
 * Designed to render identically over:
 *   - 80x25 serial console (`ttyS0` / IPMI / SSH)
 *   - 640x480 UEFI GOP / Proxmox noVNC framebuffer
 *   - Kitty / ANSI terminal sinks
 *
 * Zero `node:*` imports, strictly `erasableSyntaxOnly: true`.
 */

export type UefiDisplayMode = 'lores-80x25' | 'lores-640x480' | 'kitty-sink' | 'sectium-canvas';

export type B8gReleaseChannel = 'rolling' | 'canary' | 'stable';

export interface B8gBootConfig {
  readonly nodeName: string;
  readonly abiMagic: string;
  readonly displayMode: UefiDisplayMode;
  readonly transportEndpoint: string;
  readonly releaseChannel: B8gReleaseChannel;
  readonly warmRamResume: boolean;
  readonly vfioGpuPassthrough: boolean;
  readonly mainEntryId: string;
}

export interface B8gBootScreenOptions {
  /** Console columns (clamped to 60..80, default 80). */
  readonly width?: number;
  /** Emit VT100/ANSI color & optional screen-clear sequences (default false). */
  readonly ansi?: boolean;
  /** Clear screen and home cursor (`\x1b[2J\x1b[H`) when `ansi` is true. */
  readonly clearScreen?: boolean;
  /** Optional footer status message. */
  readonly statusLine?: string;
}

export interface B8gBootActionResult {
  readonly config: B8gBootConfig;
  readonly message: string;
  readonly bootRequested: boolean;
}

export const DEFAULT_B8G_BOOT_CONFIG: B8gBootConfig = {
  nodeName: 'b8g-node-01',
  abiMagic: '0x33564742 (B8G_ABI_MAGIC_V3)',
  displayMode: 'lores-640x480',
  transportEndpoint: '\\\\.\\pipe\\sectium-dev',
  releaseChannel: 'rolling',
  warmRamResume: true,
  vfioGpuPassthrough: false,
  mainEntryId: 'sectium-canvas',
};

const DISPLAY_MODES: readonly UefiDisplayMode[] = [
  'lores-80x25',
  'lores-640x480',
  'kitty-sink',
  'sectium-canvas',
];

const CHANNELS: readonly B8gReleaseChannel[] = ['rolling', 'canary', 'stable'];

function padRow(text: string, width: number): string {
  const inner = width - 4;
  const clipped = text.length > inner ? text.slice(0, inner) : text.padEnd(inner, ' ');
  return `| ${clipped} |`;
}

/**
 * Renders an 80-column lo-res `80x25` / `640x480` VT100/ANSI setup & boot status
 * screen for AwesomeOs B8G.
 */
export function renderB8gBootScreen(
  cfg: Partial<B8gBootConfig> = {},
  opts: B8gBootScreenOptions = {},
): string {
  const resolved: B8gBootConfig = {
    nodeName: cfg.nodeName ?? DEFAULT_B8G_BOOT_CONFIG.nodeName,
    abiMagic: cfg.abiMagic ?? DEFAULT_B8G_BOOT_CONFIG.abiMagic,
    displayMode: cfg.displayMode ?? DEFAULT_B8G_BOOT_CONFIG.displayMode,
    transportEndpoint: cfg.transportEndpoint ?? DEFAULT_B8G_BOOT_CONFIG.transportEndpoint,
    releaseChannel: cfg.releaseChannel ?? DEFAULT_B8G_BOOT_CONFIG.releaseChannel,
    warmRamResume: cfg.warmRamResume ?? DEFAULT_B8G_BOOT_CONFIG.warmRamResume,
    vfioGpuPassthrough: cfg.vfioGpuPassthrough ?? DEFAULT_B8G_BOOT_CONFIG.vfioGpuPassthrough,
    mainEntryId: cfg.mainEntryId ?? DEFAULT_B8G_BOOT_CONFIG.mainEntryId,
  };

  const width = Math.max(60, Math.min(80, Math.floor(opts.width ?? 80)));
  const border = `+${'-'.repeat(width - 2)}+`;
  const lines = [
    border,
    padRow('AWESOME-OS B8G — UEFI / LO-RES BOOT & SETUP CONSOLE (80x25 / 640x480)', width),
    border,
    padRow(`[1] Node Identity         : ${resolved.nodeName}`, width),
    padRow(`[2] ABI Contract          : ${resolved.abiMagic}`, width),
    padRow(`[3] Display Sink          : ${resolved.displayMode}`, width),
    padRow(`[4] Host Device Pipe      : ${resolved.transportEndpoint}`, width),
    padRow(`[5] Release Channel       : ${resolved.releaseChannel}`, width),
    padRow(
      `[6] Warm-RAM .b8p Resume  : ${resolved.warmRamResume ? 'ENABLED (O(1) Resume)' : 'COLD INIT'}`,
      width,
    ),
    padRow(
      `[7] VFIO GPU Passthrough  : ${resolved.vfioGpuPassthrough ? 'ENABLED' : 'DISABLED (Safe Lo-Res)'}`,
      width,
    ),
    padRow(`[8] Bootstrap mainEntry   : ${resolved.mainEntryId}`, width),
    border,
    padRow('[B] Boot AwesomeOs B8G    [R] Reset Defaults    [3/5/6/7] Cycle', width),
    padRow(`Status: ${opts.statusLine ?? 'Ready (Zero-Node UEFI Console)'}`, width),
    border,
  ];

  const raw = lines.join('\n');
  if (!opts.ansi) return raw;
  const prefix = opts.clearScreen ? '\x1b[2J\x1b[H' : '';
  return `${prefix}\x1b[38;2;56;189;248m${raw}\x1b[0m`;
}

/**
 * Pure state-transition handler for single-key UEFI console commands (`1`–`8`, `B`, `R`).
 */
export function applyB8gBootKey(
  cfg: B8gBootConfig,
  key: string,
  value?: string,
): B8gBootActionResult {
  const k = key.trim().toUpperCase();
  if (k === '1' && value) {
    const next = value.trim();
    return { config: { ...cfg, nodeName: next }, message: `Node -> ${next}`, bootRequested: false };
  }
  if (k === '3') {
    const idx = DISPLAY_MODES.indexOf(cfg.displayMode);
    const next = DISPLAY_MODES[(idx + 1) % DISPLAY_MODES.length];
    return { config: { ...cfg, displayMode: next }, message: `Display -> ${next}`, bootRequested: false };
  }
  if (k === '4' && value) {
    const next = value.trim();
    return { config: { ...cfg, transportEndpoint: next }, message: `Pipe -> ${next}`, bootRequested: false };
  }
  if (k === '5') {
    const idx = CHANNELS.indexOf(cfg.releaseChannel);
    const next = CHANNELS[(idx + 1) % CHANNELS.length];
    return { config: { ...cfg, releaseChannel: next }, message: `Channel -> ${next}`, bootRequested: false };
  }
  if (k === '6') {
    const next = !cfg.warmRamResume;
    return {
      config: { ...cfg, warmRamResume: next },
      message: `Warm-RAM -> ${next ? 'ENABLED' : 'COLD INIT'}`,
      bootRequested: false,
    };
  }
  if (k === '7') {
    const next = !cfg.vfioGpuPassthrough;
    return {
      config: { ...cfg, vfioGpuPassthrough: next },
      message: `VFIO GPU -> ${next ? 'ENABLED' : 'DISABLED'}`,
      bootRequested: false,
    };
  }
  if (k === '8' && value) {
    const next = value.trim();
    return { config: { ...cfg, mainEntryId: next }, message: `mainEntry -> ${next}`, bootRequested: false };
  }
  if (k === 'R') {
    return {
      config: { ...DEFAULT_B8G_BOOT_CONFIG },
      message: 'Reset to safe Lo-Res defaults',
      bootRequested: false,
    };
  }
  if (k === 'B') {
    return {
      config: cfg,
      message: `Booting AwesomeOs B8G (${cfg.displayMode})...`,
      bootRequested: true,
    };
  }
  return { config: cfg, message: `Unknown UEFI key: ${key}`, bootRequested: false };
}

/**
 * Emits a declarative HTML5 `<b8g-uefi-boot>` element mirroring the current UEFI state.
 */
export function formatB8gBootElement(cfg: B8gBootConfig): string {
  return `<b8g-uefi-boot data-node="${cfg.nodeName}" data-display="${cfg.displayMode}" data-channel="${cfg.releaseChannel}" data-warm-ram="${cfg.warmRamResume}" data-vfio="${cfg.vfioGpuPassthrough}" data-main-entry="${cfg.mainEntryId}"></b8g-uefi-boot>`;
}
