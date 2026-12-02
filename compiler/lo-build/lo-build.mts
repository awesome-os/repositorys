/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/lo-build/lo-build.mts
 *
 * Sovereign 5-OS Matrix Builder & Release Packager for AwesomeOs `lo`
 * (zero Makefiles, zero WSL, optional upstream `libv8_monolith` linking).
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
  statSync,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';

interface LoModuleBuild {
  readonly name: string;
  readonly cTemplateSrc?: string;
  readonly srcs: readonly string[];
  readonly includes: readonly string[];
  readonly libs: readonly string[];
}

interface MatrixTarget {
  readonly id: string;
  readonly triple: string;
  readonly exeExt: string;
  readonly libExt: string;
  readonly hostSrc: string;
  readonly modules: readonly LoModuleBuild[];
}

interface LoBuildManifest {
  readonly name: string;
  readonly version: string;
  readonly compiler: string;
  readonly v8: { readonly artifact: string; readonly channel: string; readonly defineFlag: string; readonly casRef: string };
  readonly matrix5OS: readonly MatrixTarget[];
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const MANIFEST = JSON.parse(
  readFileSync(join(HERE, 'lo-build.manifest.json'), 'utf8') as string,
) as LoBuildManifest;
const B8G_CC = resolve(REPO_ROOT, MANIFEST.compiler);
const RELEASE_ROOT = join(REPO_ROOT, 'compiler', 'out', 'lo-release');

function sha256Of(path: string): string {
  return createHash('sha256').update(readFileSync(path) as Uint8Array).digest('hex');
}

function buildTarget(t: MatrixTarget, v8LibPath: string): { ok: boolean; artifacts: Array<{ file: string; bytes: number; sha256: string }> } {
  const outDir = join(RELEASE_ROOT, t.id);
  mkdirSync(outDir, { recursive: true });
  const isNativeWin = process.platform === 'win32' && t.id === 'win64';
  const targetFlags = isNativeWin ? [] : [`--target=${t.triple}`];
  const v8Flags = v8LibPath ? [MANIFEST.v8.defineFlag, v8LibPath] : [];
  const artifacts: Array<{ file: string; bytes: number; sha256: string }> = [];

  /* 1. Build all b8g-lo-abi.h shared modules for this target */
  for (const mod of t.modules) {
    const outLib = join(outDir, `${mod.name}${t.libExt}`);
    if (mod.cTemplateSrc) {
      const cSource = execFileSync(
        process.execPath,
        [resolve(REPO_ROOT, mod.cTemplateSrc), '--emit-c'],
        { cwd: REPO_ROOT, encoding: 'utf8' },
      ) as string;
      const args = [
        ...targetFlags,
        '-x', 'c', '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
        '-DB8G_SHARED', '-shared',
        ...mod.includes.map((inc) => `-I${resolve(REPO_ROOT, inc)}`),
        '-', '-o', outLib,
        ...mod.libs,
      ];
      execFileSync(B8G_CC, args, { cwd: REPO_ROOT, input: cSource, stdio: ['pipe', 'inherit', 'inherit'] });
    } else {
      const args = [
        ...targetFlags,
        '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
        '-DB8G_SHARED', '-shared',
        ...mod.includes.map((inc) => `-I${resolve(REPO_ROOT, inc)}`),
        ...mod.srcs.map((s) => resolve(REPO_ROOT, s)),
        '-o', outLib,
        ...mod.libs,
      ];
      execFileSync(B8G_CC, args, { cwd: REPO_ROOT, stdio: 'inherit' });
    }
    artifacts.push({ file: `${mod.name}${t.libExt}`, bytes: statSync(outLib).size, sha256: sha256Of(outLib) });
  }

  /* 2. Build lo host binary (links upstream libv8_monolith when --v8-lib is supplied) */
  const outExe = join(outDir, `lo-${t.id}${t.exeExt}`);
  const hostArgs = [
    ...targetFlags,
    '-std=c11', '-O2', '-Wall', '-Wextra', '-Wpedantic', '-Werror',
    `-I${resolve(REPO_ROOT, 'interface/kernel')}`,
    resolve(REPO_ROOT, t.hostSrc),
    '-o', outExe,
    ...v8Flags,
  ];
  execFileSync(B8G_CC, hostArgs, { cwd: REPO_ROOT, stdio: 'inherit' });
  artifacts.push({ file: `lo-${t.id}${t.exeExt}`, bytes: statSync(outExe).size, sha256: sha256Of(outExe) });

  /* 3. Emit SHA256SUMS.txt + release manifest */
  const sums = artifacts.map((a) => `${a.sha256}  ${a.file}`).join('\n') + '\n';
  writeFileSync(join(outDir, 'SHA256SUMS.txt'), sums, 'utf8');
  writeFileSync(
    join(outDir, 'lo-release.manifest.json'),
    JSON.stringify({
      name: MANIFEST.name,
      version: MANIFEST.version,
      target: t.id,
      triple: t.triple,
      v8Embedded: Boolean(v8LibPath),
      builtAt: new Date().toISOString(),
      artifacts,
    }, null, 2),
    'utf8',
  );

  /* 4. Hermetic post-build verification gate on native host */
  if (isNativeWin) {
    console.log(`[lo-build] GATE: running ${outExe} --bus ...`);
    execFileSync(outExe, ['--bus'], { cwd: REPO_ROOT, stdio: 'inherit' });
  }

  return { ok: true, artifacts };
}

const args = process.argv.slice(2);
const doBuild = args.includes('--build');
const targetArg = args.find((a) => a.startsWith('--target='))?.slice(9) ?? 'win64';
const v8LibPath = args.find((a) => a.startsWith('--v8-lib='))?.slice(9) ?? '';

if (!doBuild) {
  console.log(`[lo-build] ${MANIFEST.name} (${MANIFEST.version}) — 5-OS Matrix Plan`);
  console.log(`  compiler : ${B8G_CC} (${existsSync(B8G_CC) ? 'READY' : 'MISSING'})`);
  console.log(`  v8-link  : ${v8LibPath ? v8LibPath : `${MANIFEST.v8.casRef} (thin C11 host; pass --v8-lib=<libv8_monolith> to embed V8)`}`);
  for (const t of MANIFEST.matrix5OS) {
    console.log(`  - ${t.id.padEnd(14)} triple=${t.triple.padEnd(22)} host=lo-${t.id}${t.exeExt}  modules=${t.modules.length}`);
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
      const res = buildTarget(t, v8LibPath);
      const totalKB = (res.artifacts.reduce((s, a) => s + a.bytes, 0) / 1024).toFixed(1);
      console.log(`[lo-build] PASS target=${t.id} (${res.artifacts.length} artifacts, ${totalKB} KB) -> compiler/out/lo-release/${t.id}/`);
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
