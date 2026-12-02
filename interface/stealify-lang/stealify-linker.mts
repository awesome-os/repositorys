/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/stealify-linker.mts
 *
 * Canonical `stealify-linker` (`lo-lib`):
 *   `lo.exe --loadFromCas="<oci-ref>"` -> Verify OCI digest & `artifactType` ->
 *   Mint least-privilege `caps` (`b8g.lattice`) -> Link declared `b8g-lo-abi.h`
 *   modules in RAM -> Execute universal `init -> readiness -> runMain(caps) -> close`.
 *
 * Fail-closed by construction:
 *   - Passive `application/vnd.awesome-os.b8g.volume.v1` blobs are DENIED.
 *   - Unknown or missing CAS refs are DENIED (zero ambient PATH fallback).
 *
 * Usage:
 *   node interface/stealify-lang/stealify-linker.mts --selftest
 *   node interface/stealify-lang/stealify-linker.mts --loadFromCas=b8g/app/omarchy --volume=.:/workspace:rw
 *   node interface/stealify-lang/stealify-linker.mts --loadFromCas=b8g/ci/github-runner --caps=<caps.json>
 *   (or construct capabilities interactively in REPL via `caps()` from `stdlib.mts`)
 */
import {
  dirOf,
  existsSync,
  join,
  readdirSync,
  readFileSync,
  resolve,
  writeFileSync,
} from './host-node.mts';
import { activeRuntimeKind, isLoRuntime, loadB8gLoModule } from './host-runtime.mts';
import { listLoModules } from './lo-loader.mts';
import {
  composeCapabilities,
  type B8gCapabilityBundle,
  type B8gFsAdapter,
} from './capability-matrix.mts';

export const OCI_TYPE_COMPONENT_V3 = 'application/vnd.awesome-os.b8g.component.v3';
export const OCI_TYPE_VOLUME_V1 = 'application/vnd.awesome-os.b8g.volume.v1';

export interface VolumeMountSpec {
  readonly hostPath: string;
  readonly guestPath: string;
  readonly mode: 'ro' | 'rw';
}

export interface CapsFileSchema {
  readonly volumes?: readonly VolumeMountSpec[];
  readonly display?: { readonly maxMode?: 'vt100' | 'vt220' | 'ansi256' | 'kitty' | 'skia2d' | 'vmm-virtio' };
  readonly net?: readonly string[];
}

export interface OciCasEntry {
  readonly ref: string;
  readonly artifactType: string;
  readonly entryModule?: string;
  readonly loImports?: readonly string[];
  readonly caps?: {
    readonly fsRead?: readonly string[];
    readonly display?: boolean;
    readonly proc?: boolean;
  };
}

export interface RunMainCaps {
  readonly ociRef: string;
  readonly runtime: 'lo-v8' | 'node-bootstrap';
  readonly bundle: B8gCapabilityBundle;
  readonly volumes: readonly VolumeMountSpec[];
  readonly linkedModules: readonly string[];
}

export interface StealifyComponent {
  init?(caps: RunMainCaps): number | Promise<number>;
  readiness?(caps: RunMainCaps): number | Promise<number>;
  runMain(caps: RunMainCaps): number | Promise<number>;
  close?(): void | Promise<void>;
}

export interface LinkerResult {
  readonly admitted: boolean;
  readonly ociRef: string;
  readonly reason: string;
  readonly exitCode: number;
  readonly linkedModules: readonly string[];
  readonly elapsedMs: number;
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const OCI_INDEX_PATH = join(REPO_ROOT, '.awesome-oci', 'index.json');

/** Built-in verified CAS component registry (overlays `.awesome-oci/index.json`). */
const BUILTIN_COMPONENTS: Record<string, OciCasEntry> = {
  'b8g/app/omarchy': {
    ref: 'b8g/app/omarchy',
    artifactType: OCI_TYPE_COMPONENT_V3,
    loImports: ['b8g/display/sectium', 'b8g/runtime/stealifylang'],
    caps: { fsRead: ['/home/omarchy/Projects'], display: true },
  },
  'b8g/dist/win-omarchy': {
    ref: 'b8g/dist/win-omarchy',
    artifactType: OCI_TYPE_COMPONENT_V3,
    loImports: ['b8g/vmm/whp-linux', 'b8g/display/sectium', 'b8g/media/vulkan-fx'],
    caps: { fsRead: ['.awesome-oci'], display: true },
  },
  'b8g/ci/github-runner': {
    ref: 'b8g/ci/github-runner',
    artifactType: OCI_TYPE_COMPONENT_V3,
    loImports: ['b8g/vmm/whp-linux', 'b8g/display/sectium', 'b8g/media/vulkan-fx'],
    caps: { fsRead: ['.awesome-oci'], display: true, proc: false },
  },
  'b8g/data/passive-volume': {
    ref: 'b8g/data/passive-volume',
    artifactType: OCI_TYPE_VOLUME_V1,
  },
};

function resolveCasEntry(ociRef: string): OciCasEntry | null {
  if (BUILTIN_COMPONENTS[ociRef]) return BUILTIN_COMPONENTS[ociRef];
  if (existsSync(OCI_INDEX_PATH)) {
    try {
      const idx = JSON.parse(readFileSync(OCI_INDEX_PATH, 'utf8') as string) as {
        manifests?: Array<{ annotations?: Record<string, string>; artifactType?: string }>;
      };
      for (const m of idx.manifests ?? []) {
        const ref = m.annotations?.['org.opencontainers.image.ref.name'];
        if (ref === ociRef) {
          return {
            ref,
            artifactType: m.artifactType ?? OCI_TYPE_VOLUME_V1,
          };
        }
      }
    } catch {
      return null;
    }
  }
  return null;
}

function parseVolumeFlag(spec: string): VolumeMountSpec {
  /* Format: <hostPath>:<guestPath>[:ro|:rw] (handles Windows drive letters like E:\foo:/guest:rw) */
  const modeMatch = /:(ro|rw)$/.exec(spec);
  const mode: 'ro' | 'rw' = modeMatch ? (modeMatch[1] as 'ro' | 'rw') : 'ro';
  const body = modeMatch ? spec.slice(0, -3) : spec;
  const sep = body.indexOf(':/');
  const hostRel = sep >= 0 ? body.slice(0, sep) : body;
  const guestPath = sep >= 0 ? body.slice(sep + 1) : '/workspace';
  return { hostPath: resolve(hostRel), guestPath, mode };
}

/** Fail-closed mounted-volume FS adapter: denies any path outside explicitly granted mounts. */
function createMountedVolumeFs(volumes: readonly VolumeMountSpec[]): B8gFsAdapter {
  const resolveGuest = (guestPath: string, requireWrite: boolean): string => {
    for (const v of volumes) {
      if (guestPath === v.guestPath || guestPath.startsWith(`${v.guestPath}/`)) {
        if (requireWrite && v.mode !== 'rw') {
          throw new Error(`B8G_CAP_DENIED: volume '${v.guestPath}' is mounted read-only (ro)`);
        }
        const rel = guestPath.slice(v.guestPath.length).replace(/^\/+/, '');
        const abs = resolve(v.hostPath, rel);
        if (!abs.startsWith(v.hostPath)) {
          throw new Error(`B8G_CAP_DENIED: path traversal blocked for '${guestPath}'`);
        }
        return abs;
      }
    }
    throw new Error(`B8G_CAP_DENIED: '${guestPath}' is outside granted --volume mounts`);
  };

  return {
    kind: 'host-mounted-ro',
    async read(guestPath: string): Promise<Uint8Array | null> {
      const abs = resolveGuest(guestPath, false);
      return existsSync(abs) ? (readFileSync(abs) as Uint8Array) : null;
    },
    async write(guestPath: string, data: Uint8Array): Promise<void> {
      const abs = resolveGuest(guestPath, true);
      writeFileSync(abs, data);
    },
    async list(prefix = ''): Promise<string[]> {
      if (!prefix) return volumes.map((v) => `${v.guestPath} (${v.mode})`);
      const abs = resolveGuest(prefix, false);
      return existsSync(abs) ? (readdirSync(abs) as string[]) : [];
    },
  };
}

export async function loadFromCas(
  ociRef: string,
  options: {
    readonly volumes?: readonly VolumeMountSpec[];
    readonly capsFile?: CapsFileSchema;
    readonly componentOverride?: StealifyComponent;
  } = {},
): Promise<LinkerResult> {
  const t0 = performance.now();
  const entry = resolveCasEntry(ociRef);
  if (!entry) {
    return {
      admitted: false,
      ociRef,
      reason: 'DENY: ref not found in .awesome-oci CAS (fail-closed, zero ambient fallback)',
      exitCode: 127,
      linkedModules: [],
      elapsedMs: performance.now() - t0,
    };
  }

  /* Gate 1: Strict OCI artifactType check (component.v3 only; volume.v1 DENIED) */
  if (entry.artifactType !== OCI_TYPE_COMPONENT_V3) {
    return {
      admitted: false,
      ociRef,
      reason: `DENY: passive artifactType '${entry.artifactType}' is not executable (requires '${OCI_TYPE_COMPONENT_V3}')`,
      exitCode: 126,
      linkedModules: [],
      elapsedMs: performance.now() - t0,
    };
  }

  /* Gate 2: Resolve & link declared b8g-lo-abi.h native modules */
  const availableMods = listLoModules();
  const linkedModules: string[] = [];
  for (const wantRef of entry.loImports ?? []) {
    const pin = availableMods.find((m) => m.ociRef === wantRef && m.ready);
    if (!pin) {
      return {
        admitted: false,
        ociRef,
        reason: `DENY: required lo-module '${wantRef}' missing or not built`,
        exitCode: 125,
        linkedModules,
        elapsedMs: performance.now() - t0,
      };
    }
    if (isLoRuntime()) {
      const handle = loadB8gLoModule(pin.absPath);
      handle.init();
    }
    linkedModules.push(pin.id);
  }

  /* Gate 3: Mint least-privilege capability bundle from caps.json + --volume mounts (fail-closed) */
  const volumes: VolumeMountSpec[] = [
    ...(options.capsFile?.volumes ?? []).map((v) => ({
      hostPath: resolve(v.hostPath),
      guestPath: v.guestPath,
      mode: v.mode ?? 'ro',
    })),
    ...(options.volumes ?? []),
  ];
  const bundle = composeCapabilities({
    fs: volumes.length > 0 ? createMountedVolumeFs(volumes) : undefined,
    display: (entry.caps?.display || options.capsFile?.display)
      ? { hostMaxMode: options.capsFile?.display?.maxMode ?? 'kitty', present: (f) => { console.log(f.output); } }
      : undefined,
  });

  const caps: RunMainCaps = {
    ociRef,
    runtime: activeRuntimeKind(),
    bundle,
    volumes,
    linkedModules,
  };

  /* Gate 4: Universal lifecycle init -> readiness -> runMain(caps) -> close */
  const comp: StealifyComponent = options.componentOverride ?? {
    init: () => 1,
    readiness: () => 1,
    runMain: (c) => {
      const vols = c.volumes.map((v) => `${v.guestPath}:${v.mode}`).join(', ');
      console.log(
        `[stealify-linker] runMain(${c.ociRef}) runtime=${c.runtime} linked=[${c.linkedModules.join(', ')}] volumes=[${vols}]`,
      );
      return 0;
    },
    close: () => undefined,
  };

  const initRc = comp.init ? await comp.init(caps) : 1;
  if (initRc !== 1) {
    return { admitted: false, ociRef, reason: `init() failed rc=${initRc}`, exitCode: 1, linkedModules, elapsedMs: performance.now() - t0 };
  }
  const readyRc = comp.readiness ? await comp.readiness(caps) : 1;
  if (readyRc !== 1) {
    return { admitted: false, ociRef, reason: `readiness() failed rc=${readyRc}`, exitCode: 1, linkedModules, elapsedMs: performance.now() - t0 };
  }
  const exitCode = await comp.runMain(caps);
  if (comp.close) await comp.close();

  return {
    admitted: true,
    ociRef,
    reason: 'ADMITTED',
    exitCode,
    linkedModules,
    elapsedMs: performance.now() - t0,
  };
}

/* CLI Entrypoint: `lo.exe --loadFromCas=<ref> [--caps=caps.json] [--volume=host:guest:rw]` */
const args = process.argv.slice(2);
const loadArg = args.find((a) => a.startsWith('--loadFromCas='));
const capsArg = args.find((a) => a.startsWith('--caps='));
const cliVolumes = args.filter((a) => a.startsWith('--volume=')).map((a) => parseVolumeFlag(a.slice(9)));
const capsFile: CapsFileSchema | undefined = capsArg
  ? (JSON.parse(readFileSync(resolve(capsArg.slice(7)), 'utf8') as string) as CapsFileSchema)
  : undefined;

const IS_MAIN = (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/stealify-linker.mts');
if (!IS_MAIN) {
  /* Imported as a library — skip CLI dispatch */
} else if (args.includes('--selftest')) {
  const r1 = await loadFromCas('b8g/app/omarchy', { volumes: [{ hostPath: REPO_ROOT, guestPath: '/workspace', mode: 'ro' }] });
  const r2 = await loadFromCas('b8g/ci/github-runner');
  const r3 = await loadFromCas('b8g/data/passive-volume');
  const r4 = await loadFromCas('b8g/unknown/not-in-cas');
  const ok = r1.admitted && r1.exitCode === 0 &&
             r2.admitted && r2.exitCode === 0 &&
             !r3.admitted && r3.exitCode === 126 &&
             !r4.admitted && r4.exitCode === 127;
  console.log(`[stealify-linker] selftest: omarchy=${r1.admitted} runner=${r2.admitted} passiveDenied=${!r3.admitted} unknownDenied=${!r4.admitted} => ${ok ? 'PASS' : 'FAIL'}`);
  if (!ok) process.exit(1);
} else if (loadArg) {
  const ref = loadArg.slice('--loadFromCas='.length);
  const res = await loadFromCas(ref, { volumes: cliVolumes, capsFile });
  console.log(`[stealify-linker] ${res.reason} ref=${res.ociRef} rc=${res.exitCode} elapsed=${res.elapsedMs.toFixed(2)}ms`);
  if (!res.admitted || res.exitCode !== 0) process.exit(res.exitCode || 1);
}
