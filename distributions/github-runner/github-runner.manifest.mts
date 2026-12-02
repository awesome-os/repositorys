/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/github-runner/github-runner.manifest.mts
 *
 * Pure BlastTriplet-versioned StealifyLang manifest for `awesome-os-github-runner`.
 * Composes `awesome-os-rolling-base` + `runner-core.mts` + `remote-hil-display.mts`.
 */
import {
  dirOf,
  readFileSync,
  resolve,
  sha512Hex,
} from '../../interface/stealify-lang/host-node.mts';
import { computeBlastTriplet } from '../../interface/stealify-lang/blast-triplet.mts';
import { resolveRollingBaseManifest } from '../rolling-base/rolling-base.manifest.mts';

export interface GithubRunnerManifest {
  readonly schemaVersion: 2;
  readonly distribution: 'awesome-os-github-runner';
  readonly inherits: string;
  readonly channel: 'rolling';
  readonly versioning: 'blast-triplet';
  readonly version: string;
  readonly license: 'BSL-1.1 / BSD-3-Clause';
  readonly replaces: {
    readonly legacyRunner: string;
    readonly legacyFootprintMB: number;
    readonly awesomeOsFootprintMB: number;
  };
  readonly capabilities: readonly string[];
  readonly githubHooks: {
    readonly repo: 'https://github.com/awesome-os/github-hooks.git';
    readonly policy: 'whitelist-only+lfs-text-pointers';
  };
  readonly linuxImages: {
    readonly kernel: 'E:\\awesome-os.oci\\netboot\\vmlinuz-virt';
    readonly initrd: 'compiler/out/sectium-linux/b8g-sectium-linux.cpio.gz';
    readonly uefiLiveImg: 'compiler/out/sectium-linux/awesome-os-live-x86_64.img';
    readonly netbootRepo: 'https://github.com/awesome-os/cas-netboot.git';
    readonly ociRegistry: 'ghcr.io/awesome-os/awesome-oci';
    readonly dockerImagesRepo: 'https://github.com/dockerimages/awesome-os.git';
    readonly containers: readonly string[];
  };
  readonly hilTransport: {
    readonly protocol: 'b8g-hil-ndjson-v1';
    readonly win32Pipe: '\\\\.\\pipe\\b8g-hil-display';
    readonly posixSocket: '/tmp/b8g-hil-display.sock';
    readonly httpIpcForbidden: true;
  };
}

const HERE = dirOf(import.meta.url);

export function resolveGithubRunnerManifest(): GithubRunnerManifest {
  const base = resolveRollingBaseManifest();
  const coreT = computeBlastTriplet(readFileSync(resolve(HERE, 'runner-core.mts'), 'utf8') as string);
  const hilT = computeBlastTriplet(readFileSync(resolve(HERE, 'remote-hil-display.mts'), 'utf8') as string);
  const abi = sha512Hex(`${base.version.slice(0, 12)}:${coreT.abi}:${hilT.abi}`);
  const ast = sha512Hex(`${base.version.slice(13, 25)}:${coreT.ast}:${hilT.ast}`);
  const src = sha512Hex(`${base.version.slice(26, 38)}:${coreT.src}:${hilT.src}`);
  const version = `${abi.slice(0, 12)}.${ast.slice(0, 12)}.${src.slice(0, 12)}`;

  return {
    schemaVersion: 2,
    distribution: 'awesome-os-github-runner',
    inherits: `awesome-os/rolling-base=${base.version}`,
    channel: 'rolling',
    versioning: 'blast-triplet',
    version,
    license: 'BSL-1.1 / BSD-3-Clause',
    replaces: {
      legacyRunner: 'actions/runner (.NET 8 ~250 MB) + actions/checkout (full git clone)',
      legacyFootprintMB: 2480,
      awesomeOsFootprintMB: 21.5,
    },
    capabilities: [
      'cas-zero-checkout',
      'lo-in-ram-linking',
      'whp-ephemeral-microvm',
      'virtio-mmio-v2',
      'remote-hil-display',
      'b8g-klog-flight-recorder',
      'rolling-base-projectors',
      'github-hooks-whitelist',
    ],
    githubHooks: {
      repo: 'https://github.com/awesome-os/github-hooks.git',
      policy: 'whitelist-only+lfs-text-pointers',
    },
    linuxImages: {
      kernel: 'E:\\awesome-os.oci\\netboot\\vmlinuz-virt',
      initrd: 'compiler/out/sectium-linux/b8g-sectium-linux.cpio.gz',
      uefiLiveImg: 'compiler/out/sectium-linux/awesome-os-live-x86_64.img',
      netbootRepo: 'https://github.com/awesome-os/cas-netboot.git',
      ociRegistry: 'ghcr.io/awesome-os/awesome-oci',
      dockerImagesRepo: 'https://github.com/dockerimages/awesome-os.git',
      containers: [
        'ghcr.io/dockerimages/github-runner:latest',
        'ghcr.io/dockerimages/holo-e2e-runner:latest',
        'ghcr.io/dockerimages/holo-e2e-lite:latest',
        'ghcr.io/dockerimages/holo-cpp:latest',
        'ghcr.io/dockerimages/holo-node:latest',
        'ghcr.io/dockerimages/holo-py:latest',
        'ghcr.io/dockerimages/holo-jvm:latest',
        'ghcr.io/dockerimages/holo-php:latest',
        'ghcr.io/dockerimages/holo-ruby:latest',
        'ghcr.io/dockerimages/t2linux:latest',
      ],
    },
    hilTransport: {
      protocol: 'b8g-hil-ndjson-v1',
      win32Pipe: '\\\\.\\pipe\\b8g-hil-display',
      posixSocket: '/tmp/b8g-hil-display.sock',
      httpIpcForbidden: true,
    },
  };
}
