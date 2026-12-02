/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/lo-build/lo-build.manifest.mts
 *
 * Composable StealifyLang 5-OS Matrix Build Manifest for `lo`.
 * Replaces static `lo-build.manifest.json` — zero copy-paste across OS targets
 * and direct in-process dynamic `import()` for `c-template.mts` modules (zero child spawn).
 */

export interface LoModuleBuild {
  readonly name: string;
  /** Dynamic in-process C11 source emitter (replaces `.c`/`.h` files on disk) */
  readonly emitC?: () => Promise<string>;
  readonly srcs?: readonly string[];
  readonly includes: readonly string[];
  readonly libs: readonly string[];
}

export interface MatrixTarget {
  readonly id: string;
  readonly triple: string;
  readonly exeExt: string;
  readonly libExt: string;
  readonly hostSrc: string;
  readonly modules: readonly LoModuleBuild[];
}

export interface LoBuildManifest {
  readonly schemaVersion: 2;
  readonly name: string;
  readonly versioning: 'blast-triplet';
  readonly compiler: string;
  readonly v8: {
    readonly artifact: string;
    readonly channel: string;
    readonly dupV8Bytes: 0;
    readonly defineFlag: string;
    readonly casRef: string;
  };
  readonly matrix5OS: readonly MatrixTarget[];
}

const HOST_SRC = 'interface/kernel/b8g-lo-host.c';

const COMMON_MODULES: readonly LoModuleBuild[] = [
  {
    name: 'b8g-wasi',
    srcs: [
      'interface/stealify-lang/lo-wasi/b8g-lo-wasi.c',
      'kernel/b8g-kernel.c',
      'sysroot/b8g-si.c',
      'interface/core/wasi/wasi-host.c',
    ],
    includes: ['kernel', 'sysroot', 'sysroot/include', 'interface/core/wasi', 'interface/kernel'],
    libs: [],
  },
  {
    name: 'b8g-web-slab',
    emitC: async () => (await import('../../interface/kernel/b8g-web-slab.mts')).emitWebSlabC11(),
    includes: ['interface/kernel'],
    libs: [],
  },
];

const WIN64_ONLY_MODULES: readonly LoModuleBuild[] = [
  {
    name: 'b8g-display-win32',
    srcs: ['interface/display/sectium-display/win32-window.c'],
    includes: ['kernel/boot', 'bootstrap-c/include', 'interface/kernel'],
    libs: ['-luser32', '-lgdi32'],
  },
  {
    name: 'whp-linux',
    srcs: ['interface/kernel/whp-linux.c'],
    includes: ['interface/kernel'],
    libs: [],
  },
  {
    name: 'vk-probe',
    emitC: async () => (await import('../../interface/kernel/vk-probe.mts')).emitVkProbeC11(),
    includes: ['interface/kernel'],
    libs: [],
  },
];

export const LO_BUILD_MANIFEST: LoBuildManifest = {
  schemaVersion: 2,
  name: 'awesome-os-lo-build',
  versioning: 'blast-triplet',
  compiler: 'compiler/out/oci/bin/b8g-cc.exe',
  v8: {
    artifact: 'libv8_monolith',
    channel: 'upstream-latest',
    dupV8Bytes: 0,
    defineFlag: '-DB8G_WITH_V8',
    casRef: 'awesome-os/chromium-baseline:libv8_monolith',
  },
  matrix5OS: [
    { id: 'win64',         triple: 'x86_64-w64-mingw32',    exeExt: '.exe', libExt: '.dll',   hostSrc: HOST_SRC, modules: [...WIN64_ONLY_MODULES, ...COMMON_MODULES] },
    { id: 'linux-x64',     triple: 'x86_64-linux-musl',     exeExt: '',     libExt: '.so',    hostSrc: HOST_SRC, modules: COMMON_MODULES },
    { id: 'linux-arm64',   triple: 'aarch64-linux-musl',    exeExt: '',     libExt: '.so',    hostSrc: HOST_SRC, modules: COMMON_MODULES },
    { id: 'macos-arm64',   triple: 'aarch64-apple-darwin',  exeExt: '',     libExt: '.dylib', hostSrc: HOST_SRC, modules: COMMON_MODULES },
    { id: 'android-arm64', triple: 'aarch64-linux-android', exeExt: '',     libExt: '.so',    hostSrc: HOST_SRC, modules: COMMON_MODULES },
  ],
};
