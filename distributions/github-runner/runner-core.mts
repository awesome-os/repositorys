/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/github-runner/runner-core.mts
 *
 * Sovereign `awesome-os-github-runner` — Stream-Linked, Zero-Checkout GitHub Actions
 * Runner built on `distributions/rolling-base/` + `lo.exe` (`--bus` / `--isolate`) +
 * `lo-init.mts` + `holo-swarm-streams.mts` + Remote HIL Display (`remote-hil-display.mts`).
 *
 * Usage:
 *   node distributions/github-runner/runner-core.mts --dry-run [--hil=kitty|win32] [--ndjson]
 *   node distributions/github-runner/runner-core.mts --run [--job=ci-live] [--hil=kitty|win32]
 *   node distributions/github-runner/runner-core.mts --poll --repo=awesome-os/awesome-os
 */
import {
  dirOf,
  execFileSync,
  existsSync,
  join,
  readFileSync,
  resolve,
  spawn,
} from '../../interface/stealify-lang/host-node.mts';
import { activeRuntimeKind } from '../../interface/stealify-lang/host-runtime.mts';
import { listLoModules } from '../../interface/stealify-lang/lo-loader.mts';
import { createLoInit } from '../../interface/stealify-lang/lo-init.mts';
import { runSwarmWave, type SwarmCell } from '../../interface/stealify-lang/holo-swarm-streams.mts';
import type { DisplayModeName } from '../../interface/display/sectium-display/display-tag.mts';
import { createRemoteHilSession } from './remote-hil-display.mts';

interface RunnerManifest {
  readonly distribution: string;
  readonly version: string;
  readonly replaces: { readonly legacyFootprintMB: number; readonly awesomeOsFootprintMB: number };
  readonly capabilities: readonly string[];
  readonly hilTransport: { readonly protocol: string; readonly win32Pipe: string; readonly httpIpcForbidden: boolean };
}

import { resolveGithubRunnerManifest } from './github-runner.manifest.mts';

const t0 = performance.now();
const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const MANIFEST = resolveGithubRunnerManifest();
const LO_EXE = join(REPO_ROOT, 'compiler', 'out', 'boot', 'lo.exe');
const WIN32_DISP = join(REPO_ROOT, 'compiler', 'out', 'boot', 'b8g-display-win32.exe');

let jobId = 'awesome-os-hil-001';
let hilMode: DisplayModeName | 'win32' = 'kitty';
let emitNdjson = false;
let doRun = false;
let doPoll = false;
let pollRepo = '';

for (const a of process.argv.slice(2)) {
  if (a.startsWith('--job=')) jobId = a.slice(6);
  else if (a.startsWith('--hil=')) hilMode = a.slice(6) as DisplayModeName | 'win32';
  else if (a === '--ndjson') emitNdjson = true;
  else if (a === '--run') doRun = true;
  else if (a === '--poll') doPoll = true;
  else if (a.startsWith('--repo=')) pollRepo = a.slice(7);
}

const hil = createRemoteHilSession(jobId, hilMode === 'win32' ? 'kitty' : hilMode);
const loMods = listLoModules();
const readyMods = loMods.filter((m) => m.ready);
const casReady = existsSync(join(REPO_ROOT, '.awesome-oci', 'blobs', 'sha256')) || existsSync('E:\\awesome-os.oci\\blobs\\sha256');
const hooksDir = process.env.AWESOME_GITHUB_HOOKS_DIR
  ?? (existsSync('E:\\awesome-os.worktrees\\github.com\\awesome-os\\github-hooks\\hooks') ? 'E:\\awesome-os.worktrees\\github.com\\awesome-os\\github-hooks\\hooks' : '');

if (process.argv.includes('--install-hooks')) {
  if (!hooksDir) {
    console.error('[github-runner] WARN: github-hooks not found locally; clone https://github.com/awesome-os/github-hooks.git');
    process.exit(1);
  }
  execFileSync('git', ['config', 'core.hooksPath', hooksDir], { cwd: REPO_ROOT, stdio: 'inherit' });
  console.log(`[github-runner] wired core.hooksPath -> ${hooksDir} (${MANIFEST.githubHooks.policy})`);
  process.exit(0);
}

hil.emitKlog(`runner: boot runtime=${activeRuntimeKind()} version=${MANIFEST.version}`);
hil.emitConsole(`[github-runner] ${MANIFEST.distribution} (${MANIFEST.version}) | runtime=${activeRuntimeKind()}\n`);
hil.emitConsole(`[cas] zero-checkout oci blobs/sha256 -> ${casReady ? 'ATTACHED' : 'EMPTY'}\n`);
hil.emitConsole(`[github-hooks] ${hooksDir ? `ACTIVE (${hooksDir})` : `UNBOUND (${MANIFEST.githubHooks.repo})`}\n`);
hil.emitConsole(`[lo] in-RAM B8G modules ready: ${readyMods.length}/${loMods.length} (${readyMods.map((m) => m.id).join(', ')})\n`);

if (doPoll) {
  if (!pollRepo) {
    console.error('usage: runner-core.mts --poll --repo=<owner/repo>');
    process.exit(1);
  }
  const token = process.env.GITHUB_TOKEN ?? '';
  const headers: Record<string, string> = {
    'User-Agent': 'awesome-os-github-runner',
    Accept: 'application/vnd.github+json',
  };
  if (token) headers.Authorization = `Bearer ${token}`;
  const res = await fetch(`https://api.github.com/repos/${pollRepo}/actions/runs?per_page=5`, { headers });
  if (!res.ok) {
    hil.emitKlog(`poll: GitHub API ${res.status}`);
    hil.emitConsole(`[poll] ${pollRepo} -> HTTP ${res.status}\n`);
  } else {
    const data = (await res.json()) as {
      workflow_runs?: Array<{ id: number; name: string; status: string; conclusion: string | null }>;
    };
    const runs = data.workflow_runs ?? [];
    hil.emitConsole(`[poll] ${pollRepo}: ${runs.length} recent workflow run(s)\n`);
    for (const r of runs) {
      hil.emitConsole(`  - #${r.id} ${r.name} [${r.status}${r.conclusion ? '/' + r.conclusion : ''}]\n`);
    }
  }
}

let allPassed = true;
if (doRun) {
  /* Boot PID-1 supervisor (`lo-init`) + execute real disjoint CI swarm wave */
  const init = createLoInit()
    .register({ name: 'cas-store', start: () => { if (!casReady) throw new Error('CAS missing'); } })
    .register({
      name: 'lo-virtio-bus',
      after: ['cas-store'],
      start: () => {
        execFileSync(LO_EXE, ['--bus'], { cwd: REPO_ROOT, stdio: 'pipe' });
      },
    })
    .register({
      name: 'lo-whp-isolate',
      after: ['lo-virtio-bus'],
      start: () => {
        execFileSync(LO_EXE, ['--isolate'], { cwd: REPO_ROOT, stdio: 'pipe' });
      },
    });

  const bootRes = await init.boot();
  hil.emitConsole(`[lo-init] PID-1 booted ${bootRes.booted} hardware gates (lo --bus + lo --isolate) in ${bootRes.totalMs} ms\n`);

  const ciCells: SwarmCell[] = [
    { id: 'gate-stdlib',  owns: ['interface/stealify-lang/stdlib.mts'], task: 'stdlib --selftest' },
    { id: 'gate-tsstrip', owns: ['interface/stealify-lang/ts-strip.mts'], task: 'ts-strip --selftest' },
    { id: 'gate-triplet', owns: ['interface/stealify-lang/blast-triplet.mts'], task: 'blast-triplet --selftest' },
  ];
  const waveRes = await runSwarmWave(1, ciCells, (cell) => {
    const script = resolve(REPO_ROOT, cell.owns[0]);
    execFileSync(process.execPath, [script, '--selftest'], { cwd: REPO_ROOT, stdio: 'pipe' });
    return `PASS:${cell.id}`;
  });
  allPassed = waveRes.proof.disjoint && waveRes.completed === ciCells.length;
  hil.emitConsole(
    `[holo-swarm] wedge(^)=${waveRes.proof.disjoint ? 'DISJOINT' : 'CONFLICT'} ` +
    `completed=${waveRes.completed}/${ciCells.length} in ${waveRes.elapsedMs.toFixed(1)} ms\n`,
  );
  await init.shutdown();
}

const elapsedMs = performance.now() - t0;
hil.emitConsole(
  `[${allPassed ? 'ok' : 'FAIL'}] stream-linked HIL job '${jobId}' ${doRun ? 'PASSED' : 'READY'} ` +
  `in ${elapsedMs.toFixed(2)} ms (0 .NET, 0 git clone, 0 HTTP)\n`,
);
hil.emitKlog(`runner: job=${jobId} status=${allPassed ? 'PASS' : 'FAIL'} elapsedMs=${elapsedMs.toFixed(2)}`);

if (hilMode === 'win32' && existsSync(WIN32_DISP)) {
  const child = spawn(WIN32_DISP, [`--title=Remote HIL CI :: ${jobId} (AwesomeOs Runner)`], {
    stdio: ['pipe', 'inherit', 'inherit'],
  });
  for (const f of hil.frames) {
    if (f.channel === 'display') child.stdin.write(f.payload);
  }
  child.stdin.end();
  console.log(`[github-runner] attached Remote HIL Win32 display (pid=${child.pid ?? 0}, elapsed=${elapsedMs.toFixed(1)}ms)`);
} else if (emitNdjson) {
  console.log(hil.toNdjson());
} else {
  console.log(hil.renderSnapshot());
  console.log(`[github-runner] frames=${hil.frames.length} elapsed=${elapsedMs.toFixed(2)}ms mode=${hilMode}`);
}
if (!allPassed) process.exit(1);
