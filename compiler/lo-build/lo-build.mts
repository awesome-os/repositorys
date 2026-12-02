/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/lo-build/lo-build.mts
 *
 * Sovereign 5-OS Matrix Builder & Release Packager for AwesomeOs `lo`
 * (zero Makefiles, zero WSL, pure BlastTriplet versioning `<abi12>.<ast12>.<src12>`).
 *
 * Usage:
 *   node compiler/lo-build/lo-build.mts --plan
 *   node compiler/lo-build/lo-build.mts --build --target=win64 [--v8-lib=<path/to/libv8_monolith.a>]
 *   node compiler/lo-build/lo-build.mts --build --target=all
 */
import {
  createHash,
  dirOf,
  execFileSync,
  existsSync,
  join,
  mkdirSync,
  readFileSync,
  resolve,
  resolveOciRoot,
  sha512Hex,
  statSync,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';

function copyBlob(src: string, dst: string): void {
  writeFileSync(dst, readFileSync(src) as Uint8Array);
}
import {
  computeBlastTriplet,
  type BlastTriplet,
} from '../../interface/stealify-lang/blast-triplet.mts';
import {
  LO_BUILD_MANIFEST as MANIFEST,
  type LoModuleBuild,
  type MatrixTarget,
} from './lo-build.manifest.mts';

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const B8G_CC = resolve(REPO_ROOT, MANIFEST.compiler);
const RELEASE_ROOT = join(REPO_ROOT, 'compiler', 'out', 'lo-release');
const OCI_ROOT = resolveOciRoot(REPO_ROOT);
const CAS_TRIPLET_DIR = join(OCI_ROOT, 'blobs', 'triplet');
const TRIPLET_INDEX_PATH = join(OCI_ROOT, 'index', 'triplet-index.json');
const REMOTE_CAS_BASE = 'https://github.com/awesome-os/awesome-oci/releases/download';

async function tryPullRemoteCas(target: string, triplet: string, ext: string, dstBlob: string): Promise<boolean> {
  const shard = triplet.slice(0, 2);
  const url = `${REMOTE_CAS_BASE}/cas-${shard}/${target}-${triplet}${ext}`;
  try {
    const res = await fetch(url, { redirect: 'follow' });
    if (!res.ok) return false;
    const buf = new Uint8Array(await res.arrayBuffer());
    if (buf.byteLength < 64) return false;
    writeFileSync(dstBlob, buf);
    return true;
  } catch {
    return false;
  }
}

interface TripletIndexEntry {
  readonly label: string;
  readonly target: string;
  readonly file: string;
  readonly triplet: string;
  readonly sha256: string;
  readonly bytes: number;
  readonly casPath: string;
  readonly source: string;
}

function loadTripletIndex(): Record<string, TripletIndexEntry> {
  if (!existsSync(TRIPLET_INDEX_PATH)) return {};
  try {
    return JSON.parse(readFileSync(TRIPLET_INDEX_PATH, 'utf8') as string) as Record<string, TripletIndexEntry>;
  } catch {
    return {};
  }
}

function saveTripletIndex(index: Record<string, TripletIndexEntry>): void {
  mkdirSync(resolve(TRIPLET_INDEX_PATH, '..'), { recursive: true });
  writeFileSync(TRIPLET_INDEX_PATH, JSON.stringify(index, null, 2) + '\n', 'utf8');
}

function sha256Of(path: string): string {
  return createHash('sha256').update(readFileSync(path) as Uint8Array).digest('hex');
}

async function resolveModuleSource(mod: LoModuleBuild): Promise<string> {
  if (mod.emitC) return await mod.emitC();
  return (mod.srcs ?? [])
    .map((s) => readFileSync(resolve(REPO_ROOT, s), 'utf8') as string)
    .join('\n');
}

function combineTriplets(triplets: readonly BlastTriplet[]): BlastTriplet {
  const abi = sha512Hex(triplets.map((t) => t.abi).join(':'));
  const ast = sha512Hex(triplets.map((t) => t.ast).join(':'));
  const src = sha512Hex(triplets.map((t) => t.src).join(':'));
  return { abi, ast, src, version: `${abi.slice(0, 12)}.${ast.slice(0, 12)}.${src.slice(0, 12)}` };
}

async function buildTarget(t: MatrixTarget, v8LibPath: string, noCache: boolean, remoteCas: boolean): Promise<{
  ok: boolean;
  version: string;
  casHits: number;
  compiled: number;
  artifacts: Array<{ file: string; triplet: string; cached: boolean; bytes: number; sha256: string }>;
}> {
  const outDir = join(RELEASE_ROOT, t.id);
  const casTargetDir = join(CAS_TRIPLET_DIR, t.id);
  mkdirSync(outDir, { recursive: true });
  mkdirSync(casTargetDir, { recursive: true });
  const isNativeWin = process.platform === 'win32' && t.id === 'win64';
  const targetFlags = isNativeWin ? [] : [`--target=${t.triple}`];
  const v8Flags = v8LibPath ? [MANIFEST.v8.defineFlag, v8LibPath] : [];
  const artifacts: Array<{ file: string; triplet: string; cached: boolean; bytes: number; sha256: string }> = [];
  const targetTriplets: BlastTriplet[] = [];
  const index = loadTripletIndex();
  let casHits = 0;
  let compiled = 0;

  /* 1. Build (or materialize from Triplet OCI CAS) all b8g-lo-abi.h shared modules */
  for (const mod of t.modules) {
    const outLib = join(outDir, `${mod.name}${t.libExt}`);
    const modSource = await resolveModuleSource(mod);
    const modTriplet = computeBlastTriplet(modSource);
    targetTriplets.push(modTriplet);
    const casBlob = join(casTargetDir, `${modTriplet.version}${t.libExt}`);
    let cached = false;

    if (!noCache && (existsSync(casBlob) || (remoteCas && await tryPullRemoteCas(t.id, modTriplet.version, t.libExt, casBlob)))) {
      copyBlob(casBlob, outLib);
      cached = true;
      casHits++;
    } else {
      if (mod.emitC) {
        const args = [
          ...targetFlags,
          '-x', 'c', '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
          '-DB8G_SHARED', '-shared',
          ...mod.includes.map((inc) => `-I${resolve(REPO_ROOT, inc)}`),
          '-', '-o', outLib,
          ...mod.libs,
        ];
        execFileSync(B8G_CC, args, { cwd: REPO_ROOT, input: modSource, stdio: ['pipe', 'inherit', 'inherit'] });
      } else {
        const args = [
          ...targetFlags,
          '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
          '-DB8G_SHARED', '-shared',
          ...mod.includes.map((inc) => `-I${resolve(REPO_ROOT, inc)}`),
          ...(mod.srcs ?? []).map((s) => resolve(REPO_ROOT, s)),
          '-o', outLib,
          ...mod.libs,
        ];
        execFileSync(B8G_CC, args, { cwd: REPO_ROOT, stdio: 'inherit' });
      }
      copyBlob(outLib, casBlob);
      compiled++;
    }

    const bytes = statSync(outLib).size;
    const sha256 = sha256Of(outLib);
    artifacts.push({ file: `${mod.name}${t.libExt}`, triplet: modTriplet.version, cached, bytes, sha256 });
    index[`${t.id}:${modTriplet.version}`] = {
      label: `awesome-os/${mod.name}@${t.id}`,
      target: t.id,
      file: `${mod.name}${t.libExt}`,
      triplet: modTriplet.version,
      sha256,
      bytes,
      casPath: `.awesome-oci/blobs/triplet/${t.id}/${modTriplet.version}${t.libExt}`,
      source: mod.emitC ? `emitC:${mod.name}` : (mod.srcs ?? []).join(','),
    };
  }

  /* 2. Build (or materialize from Triplet OCI CAS) lo host binary */
  const outExe = join(outDir, `lo-${t.id}${t.exeExt}`);
  const hostSource = readFileSync(resolve(REPO_ROOT, t.hostSrc), 'utf8') as string;
  const hostTriplet = computeBlastTriplet(hostSource);
  targetTriplets.push(hostTriplet);
  const hostCasKey = v8LibPath ? `${hostTriplet.version}-v8` : hostTriplet.version;
  const hostCasBlob = join(casTargetDir, `${hostCasKey}${t.exeExt}`);
  let hostCached = false;

  if (!noCache && existsSync(hostCasBlob)) {
    copyBlob(hostCasBlob, outExe);
    hostCached = true;
    casHits++;
  } else {
    const hostArgs = [
      ...targetFlags,
      '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
      `-I${resolve(REPO_ROOT, 'interface/kernel')}`,
      resolve(REPO_ROOT, t.hostSrc),
      '-o', outExe,
      ...v8Flags,
    ];
    execFileSync(B8G_CC, hostArgs, { cwd: REPO_ROOT, stdio: 'inherit' });
    copyBlob(outExe, hostCasBlob);
    compiled++;
  }

  const hostBytes = statSync(outExe).size;
  const hostSha256 = sha256Of(outExe);
  artifacts.push({
    file: `lo-${t.id}${t.exeExt}`,
    triplet: hostTriplet.version,
    cached: hostCached,
    bytes: hostBytes,
    sha256: hostSha256,
  });
  index[`${t.id}:${hostTriplet.version}`] = {
    label: `awesome-os/lo-host@${t.id}`,
    target: t.id,
    file: `lo-${t.id}${t.exeExt}`,
    triplet: hostTriplet.version,
    sha256: hostSha256,
    bytes: hostBytes,
    casPath: `.awesome-oci/blobs/triplet/${t.id}/${hostCasKey}${t.exeExt}`,
    source: t.hostSrc,
  };

  saveTripletIndex(index);
  const releaseTriplet = combineTriplets(targetTriplets);

  /* 3. Emit SHA256SUMS.txt + pure BlastTriplet release manifest */
  const sums = artifacts.map((a) => `${a.sha256}  ${a.file}`).join('\n') + '\n';
  writeFileSync(join(outDir, 'SHA256SUMS.txt'), sums, 'utf8');
  writeFileSync(
    join(outDir, 'lo-release.manifest.json'),
    JSON.stringify({
      name: MANIFEST.name,
      version: releaseTriplet.version,
      versioning: MANIFEST.versioning,
      target: t.id,
      triple: t.triple,
      v8Embedded: Boolean(v8LibPath),
      artifacts,
    }, null, 2),
    'utf8',
  );

  /* 4. Hermetic post-build verification gate on native host */
  if (isNativeWin) {
    console.log(`[lo-build] GATE: running ${outExe} --bus ...`);
    execFileSync(outExe, ['--bus'], { cwd: REPO_ROOT, stdio: 'inherit' });
  }

  return { ok: true, version: releaseTriplet.version, casHits, compiled, artifacts };
}

const args = process.argv.slice(2);
const doBuild = args.includes('--build');
const noCache = args.includes('--no-cache');
const remoteCas = args.includes('--remote-cas');
const targetArg = args.find((a) => a.startsWith('--target='))?.slice(9) ?? 'win64';
const v8LibPath = args.find((a) => a.startsWith('--v8-lib='))?.slice(9) ?? '';

if (!doBuild) {
  console.log(`[lo-build] ${MANIFEST.name} (versioning=${MANIFEST.versioning}) — 5-OS Matrix Plan`);
  console.log(`  compiler : ${B8G_CC} (${existsSync(B8G_CC) ? 'READY' : 'MISSING'})`);
  console.log(`  v8-link  : ${v8LibPath ? v8LibPath : `${MANIFEST.v8.casRef} (thin C11 host; pass --v8-lib=<libv8_monolith> to embed V8)`}`);
  for (const t of MANIFEST.matrix5OS) {
    const hostTriplet = computeBlastTriplet(readFileSync(resolve(REPO_ROOT, t.hostSrc), 'utf8') as string);
    const modTriplets = await Promise.all(
      t.modules.map(async (m) => computeBlastTriplet(await resolveModuleSource(m))),
    );
    const composite = combineTriplets([...modTriplets, hostTriplet]);
    console.log(`  - ${t.id.padEnd(14)} triplet=${composite.version}  modules=${t.modules.length}`);
  }
  console.log('[lo-build] Run: node compiler/lo-build/lo-build.mts --build --target=win64');
} else {
  const t0 = performance.now();
  const selected = targetArg === 'all'
    ? MANIFEST.matrix5OS
    : MANIFEST.matrix5OS.filter((t) => t.id === targetArg);
  if (selected.length === 0) {
    console.error(`[lo-build] Unknown target '${targetArg}'. Available: ${MANIFEST.matrix5OS.map((t) => t.id).join(', ')}`);
    process.exit(1);
  }
  for (const t of selected) {
    try {
      const res = await buildTarget(t, v8LibPath, noCache, remoteCas);
      const totalKB = (res.artifacts.reduce((s, a) => s + a.bytes, 0) / 1024).toFixed(1);
      console.log(
        `[lo-build] PASS target=${t.id} version=${res.version} ` +
        `(cas=${res.casHits}/${res.artifacts.length} compiled=${res.compiled}, ${totalKB} KB) -> compiler/out/lo-release/${t.id}/`,
      );
    } catch (err) {
      if (targetArg === 'all' && t.id !== 'win64') {
        console.warn(`[lo-build] SKIP cross-target=${t.id} (sysroot not installed locally): ${(err as Error).message}`);
      } else {
        throw err;
      }
    }
  }
  console.log(`[lo-build] DONE in ${(performance.now() - t0).toFixed(1)} ms`);
}
