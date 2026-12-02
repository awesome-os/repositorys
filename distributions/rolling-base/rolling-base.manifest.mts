/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/rolling-base/rolling-base.manifest.mts
 *
 * Pure BlastTriplet-versioned StealifyLang manifest for `awesome-os-rolling-base`.
 * Replaces static `rolling-base.manifest.json` — zero hardcoded date/SemVer strings.
 * Every component resolves its `<abi12>.<ast12>.<src12>` triplet directly from source.
 */
import {
  dirOf,
  existsSync,
  readFileSync,
  resolve,
  sha512Hex,
} from '../../interface/stealify-lang/host-node.mts';
import {
  computeBlastTriplet,
  type BlastTriplet,
} from '../../interface/stealify-lang/blast-triplet.mts';

export interface RollingComponentSpec {
  readonly id: string;
  readonly ociRef: string;
  readonly source: string;
  readonly artifact: string;
  readonly loModule?: string;
  readonly sizeMB: number;
  readonly replaces: {
    readonly arch: readonly string[];
    readonly nix: readonly string[];
    readonly debian: readonly string[];
  };
  readonly legacySizeMB: number;
}

export interface ResolvedRollingComponent extends RollingComponentSpec {
  readonly triplet: string;
}

export interface RollingBaseManifest {
  readonly schemaVersion: 2;
  readonly distribution: 'awesome-os-rolling-base';
  readonly channel: 'rolling';
  readonly versioning: 'blast-triplet';
  readonly version: string;
  readonly casRoot: '.awesome-oci';
  readonly ociRegistry: {
    readonly repository: 'awesome-os/awesome-oci';
    readonly endpoint: 'ghcr.io/awesome-os/awesome-oci';
    readonly pinPolicy: 'always-pin-max';
    readonly shareReleasesViaCentral: true;
  };
  readonly license: 'BSL-1.1 / BSD-3-Clause';
  readonly components: readonly ResolvedRollingComponent[];
}

const REPO_ROOT = resolve(dirOf(import.meta.url), '..', '..');

const COMPONENT_SPECS: readonly RollingComponentSpec[] = [
  {
    id: 'b8g-kernel',
    ociRef: 'b8g/kernel/omarchy-wasm',
    source: 'kernel/b8g-kernel.c',
    artifact: 'compiler/out/boot/omarchy.wasm',
    sizeMB: 0.014,
    replaces: {
      arch: ['systemd-sysvcompat', 'mkinitcpio', 'dracut'],
      nix: ['systemd-minimal', 'stage-1-init'],
      debian: ['initramfs-tools', 'systemd-sysv'],
    },
    legacySizeMB: 340,
  },
  {
    id: 'linux-kernel-shared',
    ociRef: 'sha256:3133feb3561a13a58b8a585aedca7637823100237c2c0bc819484ef4f4b3064a',
    source: 'kernel/boot/linux-boot.c',
    artifact: '.awesome-oci/blobs/sha256/3133feb3561a13a58b8a585aedca7637823100237c2c0bc819484ef4f4b3064a',
    sizeMB: 16.4,
    replaces: {
      arch: ['linux', 'linux-headers', 'linux-firmware'],
      nix: ['linuxPackages.kernel', 'linux-firmware'],
      debian: ['linux-image-amd64', 'linux-headers-amd64', 'firmware-linux'],
    },
    legacySizeMB: 680,
  },
  {
    id: 'b8g-vmm-whp',
    ociRef: 'b8g/vmm/whp-linux',
    source: 'interface/kernel/whp-linux.c',
    artifact: 'compiler/out/boot/whp-linux.exe',
    loModule: 'compiler/out/boot/whp-linux.dll',
    sizeMB: 0.14,
    replaces: {
      arch: ['qemu-full', 'qemu-desktop', 'libvirt'],
      nix: ['qemu_full', 'libvirt'],
      debian: ['qemu-system-x86', 'libvirt-daemon-system'],
    },
    legacySizeMB: 520,
  },
  {
    id: 'b8g-display-sectium',
    ociRef: 'b8g/display/sectium',
    source: 'interface/display/sectium-display/win32-window.c',
    artifact: 'compiler/out/boot/b8g-display-win32.exe',
    loModule: 'compiler/out/boot/b8g-display-win32.dll',
    sizeMB: 0.22,
    replaces: {
      arch: ['chromium', 'electron', 'ghostty', 'alacritty', 'kitty', 'xterm', 'mesa-llvmpipe'],
      nix: ['chromium', 'electron', 'ghostty', 'alacritty', 'kitty'],
      debian: ['chromium', 'alacritty', 'xterm', 'libgl1-mesa-dri'],
    },
    legacySizeMB: 2150,
  },
  {
    id: 'b8g-shells',
    ociRef: 'b8g/shells/unified',
    source: 'interface/shells/shell-core.mts',
    artifact: 'interface/shells/shell-core.mts',
    sizeMB: 0.08,
    replaces: {
      arch: ['hyprland-qtutils', 'waybar', 'walker', 'mako', 'gnome-shell', 'plasma-desktop'],
      nix: ['waybar', 'walker', 'gnome-shell', 'kdePackages.plasma-desktop'],
      debian: ['gnome-shell', 'plasma-desktop', 'waybar'],
    },
    legacySizeMB: 1480,
  },
  {
    id: 'b8g-cc-toolchain',
    ociRef: 'b8g/compiler/b8g-cc',
    source: 'compiler/b8g-cc/b8g-cc.c',
    artifact: 'compiler/out/oci/bin/b8g-cc.exe',
    sizeMB: 4.2,
    replaces: {
      arch: ['gcc', 'clang', 'llvm', 'cmake', 'ninja', 'make', 'binutils'],
      nix: ['gcc', 'clang', 'llvmPackages.llvm', 'cmake', 'ninja'],
      debian: ['build-essential', 'gcc', 'clang', 'llvm', 'cmake', 'ninja-build'],
    },
    legacySizeMB: 1120,
  },
  {
    id: 'stealifylang-runtime',
    ociRef: 'b8g/runtime/stealifylang',
    source: 'interface/stealify-lang/c-template.mts',
    artifact: 'interface/stealify-lang/global-env.mts',
    loModule: 'compiler/out/boot/b8g-wasi.dll',
    sizeMB: 0.12,
    replaces: {
      arch: ['nodejs', 'npm', 'python', 'python-pip', 'man-db', 'texinfo'],
      nix: ['nodejs', 'python3', 'man-db'],
      debian: ['nodejs', 'npm', 'python3', 'man-db'],
    },
    legacySizeMB: 640,
  },
  {
    id: 'b8g-media-fx',
    ociRef: 'b8g/media/vulkan-fx',
    source: 'interface/kernel/vk-probe.mts',
    artifact: 'interface/kernel/vk-probe.mts',
    loModule: 'compiler/out/boot/vk-probe.dll',
    sizeMB: 0.09,
    replaces: {
      arch: ['pipewire-jack', 'obs-backgroundremoval'],
      nix: ['rnnoise-plugin'],
      debian: ['pipewire-audio'],
    },
    legacySizeMB: 210,
  },
  {
    id: 'b8g-web-slab',
    ociRef: 'b8g/web/slab-router',
    source: 'interface/kernel/b8g-web-slab.mts',
    artifact: 'interface/kernel/b8g-web-slab.mts',
    loModule: 'compiler/out/boot/b8g-web-slab.dll',
    sizeMB: 0.11,
    replaces: {
      arch: ['nginx', 'caddy', 'haproxy'],
      nix: ['nginx', 'caddy'],
      debian: ['nginx', 'haproxy'],
    },
    legacySizeMB: 180,
  },
];

export function resolveRollingBaseManifest(): RollingBaseManifest {
  const triplets: BlastTriplet[] = [];
  const components: ResolvedRollingComponent[] = COMPONENT_SPECS.map((spec) => {
    const srcPath = resolve(REPO_ROOT, spec.source);
    const content = existsSync(srcPath) ? (readFileSync(srcPath, 'utf8') as string) : spec.ociRef;
    const t = computeBlastTriplet(content);
    triplets.push(t);
    return { ...spec, triplet: t.version };
  });

  const abi = sha512Hex(triplets.map((t) => t.abi).join(':'));
  const ast = sha512Hex(triplets.map((t) => t.ast).join(':'));
  const src = sha512Hex(triplets.map((t) => t.src).join(':'));
  const version = `${abi.slice(0, 12)}.${ast.slice(0, 12)}.${src.slice(0, 12)}`;

  return {
    schemaVersion: 2,
    distribution: 'awesome-os-rolling-base',
    channel: 'rolling',
    versioning: 'blast-triplet',
    version,
    casRoot: '.awesome-oci',
    ociRegistry: {
      repository: 'awesome-os/awesome-oci',
      endpoint: 'ghcr.io/awesome-os/awesome-oci',
      pinPolicy: 'always-pin-max',
      shareReleasesViaCentral: true,
    },
    license: 'BSL-1.1 / BSD-3-Clause',
    components,
  };
}
