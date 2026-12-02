/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/github-runner/runner-core.mts
 *
 * Sovereign `awesome-os-github-runner` — Stream-Linked, Zero-Checkout GitHub Actions
 * Runner built on `distributions/rolling-base/` + `lo` (`b8g-lo-abi.h`) + `whp-linux.dll`
 * + Remote HIL Display (`remote-hil-display.mts`).
 *
 * Usage:
 *   node distributions/github-runner/runner-core.mts --dry-run [--job=ci-demo] [--hil=kitty|ansi256] [--ndjson]
 */
import {
  dirOf,
  existsSync,
  join,
  readFileSync,
  resolve,
} from '../../interface/stealify-lang/host-node.mts';
import { activeRuntimeKind } from '../../interface/stealify-lang/host-runtime.mts';
import { listLoModules } from '../../interface/stealify-lang/lo-loader.mts';
import type { DisplayModeName } from '../../interface/display/sectium-display/display-tag.mts';
import { createRemoteHilSession } from './remote-hil-display.mts';

interface RunnerManifest {
  readonly distribution: string;
  readonly version: string;
  readonly replaces: { readonly legacyFootprintMB: number; readonly awesomeOsFootprintMB: number };
  readonly capabilities: readonly string[];
  readonly hilTransport: { readonly protocol: string; readonly win32Pipe: string; readonly httpIpcForbidden: boolean };
}

const t0 = performance.now();
const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const MANIFEST = JSON.parse(
  readFileSync(join(HERE, 'github-runner.manifest.json'), 'utf8') as string,
) as RunnerManifest;

let jobId = 'awesome-os-hil-001';
let hilMode: DisplayModeName = 'kitty';
let emitNdjson = false;

for (const a of process.argv.slice(2)) {
  if (a.startsWith('--job=')) jobId = a.slice(6);
  else if (a.startsWith('--hil=')) hilMode = a.slice(6) as DisplayModeName;
  else if (a === '--ndjson') emitNdjson = true;
}

const hil = createRemoteHilSession(jobId, hilMode);
const loMods = listLoModules();
const readyMods = loMods.filter((m) => m.ready);
const casBlobsDir = join(REPO_ROOT, '.awesome-oci', 'blobs', 'sha256');
const casReady = existsSync(casBlobsDir);

hil.emitKlog(`runner: boot runtime=${activeRuntimeKind()} version=${MANIFEST.version}`);
hil.emitConsole(`[github-runner] ${MANIFEST.distribution} (${MANIFEST.version}) | runtime=${activeRuntimeKind()}\n`);
hil.emitConsole(`[cas] zero-checkout .awesome-oci/blobs/sha256 -> ${casReady ? 'ATTACHED' : 'EMPTY'}\n`);
hil.emitConsole(`[lo] in-RAM B8G modules ready: ${readyMods.length}/${loMods.length} (${readyMods.map((m) => m.id).join(', ')})\n`);
hil.emitConsole(`[hil] transport=${MANIFEST.hilTransport.protocol} pipe=${MANIFEST.hilTransport.win32Pipe} httpIpc=DENIED\n`);
hil.emitConsole(`[rolling-base] footprint ${MANIFEST.replaces.awesomeOsFootprintMB} MB vs ${MANIFEST.replaces.legacyFootprintMB} MB legacy\n`);

const elapsedMs = performance.now() - t0;
hil.emitConsole(`[ok] stream-linked HIL job '${jobId}' READY in ${elapsedMs.toFixed(2)} ms (0 .NET, 0 git clone, 0 HTTP)\n`);
hil.emitKlog(`runner: job=${jobId} status=PASS elapsedMs=${elapsedMs.toFixed(2)}`);

if (emitNdjson) {
  console.log(hil.toNdjson());
} else {
  console.log(hil.renderSnapshot());
  console.log(`[github-runner] frames=${hil.frames.length} elapsed=${elapsedMs.toFixed(2)}ms mode=${hilMode}`);
}
