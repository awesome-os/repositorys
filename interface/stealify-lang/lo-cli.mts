/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/lo-cli.mts
 *
 * Generic Unified Main Entrypoint for `lo` / `stealifylang`:
 *   - `-p <expr>` / `--print <expr>`  Evaluate expression with `lo`, `caps`, `stream`,
 *                                     `createRouter`, `PROTO`, `loadFromCas`, `stripTypeScript`,
 *                                     `computeBlastTriplet` in scope and print result.
 *   - `--loadFromCas=<oci-ref>`       Fail-closed CAS component execution (`runMain(caps)`).
 *   - `<file.mts>`                    Strip erasable TS in RAM (`ts-strip.mts`) and run.
 *
 * Usage:
 *   node interface/stealify-lang/lo-cli.mts -p "lo.loadModule('b8g/display/sectium')"
 *   node interface/stealify-lang/lo-cli.mts -p "caps().mount('.', '/ws', 'ro').display('kitty').stringify()"
 */
import { readFileSync, resolve } from './host-node.mts';
import { activeRuntimeKind } from './host-runtime.mts';
import { listLoModules } from './lo-loader.mts';
import { loadFromCas } from './stealify-linker.mts';
import { caps, createArena, createHostPrimitives, stream, task } from './stdlib.mts';
import { createRouter, PROTO } from './lo-router.mts';
import { stripTypeScript } from './ts-strip.mts';
import { computeBlastTriplet, computeFunctionTriplets } from './blast-triplet.mts';
import { coreutils } from './lo-coreutils.mts';
import { createLoInit } from './lo-init.mts';
import { runSwarmWave, verifyWedgeDisjoint } from './holo-swarm-streams.mts';

const loApi = {
  runtime: activeRuntimeKind(),
  list: () => listLoModules(),
  loadModule(specifier: string) {
    const mods = listLoModules();
    const hit = mods.find((m) => m.ociRef === specifier || m.id === specifier);
    if (!hit) throw new Error(`B8G_LO_NOT_FOUND: '${specifier}' not registered in rolling-base`);
    return {
      id: hit.id,
      ociRef: hit.ociRef,
      loModule: hit.loModule,
      ready: hit.ready,
      toString() {
        return `[LoModule ${hit.id} ref=${hit.ociRef} ready=${hit.ready} path=${hit.loModule}]`;
      },
    };
  },
  loadFromCas,
  router: { createRouter, PROTO },
};

const argv = process.argv.slice(2);
const pIdx = argv.findIndex((a) => a === '-p' || a === '--print');

if (pIdx >= 0) {
  const expr = argv[pIdx + 1];
  if (!expr) {
    console.error('usage: lo-cli.mts -p "<expression>"');
    process.exit(1);
  }
  const scope = {
    lo: loApi,
    caps,
    stream,
    task,
    createArena,
    createHostPrimitives,
    createRouter,
    PROTO,
    loadFromCas,
    stripTypeScript,
    computeBlastTriplet,
    computeFunctionTriplets,
    coreutils,
    createLoInit,
    holoSwarm: { runSwarmWave, verifyWedgeDisjoint },
  };
  const keys = Object.keys(scope);
  const vals = Object.values(scope);
  const AsyncFn = Object.getPrototypeOf(async function () {}).constructor as new (
    ...a: string[]
  ) => (...v: unknown[]) => Promise<unknown>;
  const fn = new AsyncFn(...keys, `return (${expr});`);
  const result = await fn(...vals);
  if (result === undefined) {
    console.log('undefined');
  } else if (typeof result === 'string') {
    console.log(result);
  } else if (result && typeof (result as { toString?: () => string }).toString === 'function' &&
             (result as { toString: () => string }).toString !== Object.prototype.toString) {
    console.log(String(result));
  } else {
    console.log(JSON.stringify(result, null, 2));
  }
} else {
  const casArg = argv.find((a) => a.startsWith('--loadFromCas='));
  if (casArg) {
    const ref = casArg.slice('--loadFromCas='.length);
    const res = await loadFromCas(ref);
    console.log(JSON.stringify(res, null, 2));
    if (!res.admitted || res.exitCode !== 0) process.exit(res.exitCode || 1);
  } else if (argv[0] && !argv[0].startsWith('--')) {
    const abs = resolve(argv[0]);
    const stripped = stripTypeScript(readFileSync(abs, 'utf8') as string, { rewriteHostToLo: false });
    const dataUrl = `data:text/javascript;base64,${Buffer.from(stripped.code, 'utf8').toString('base64')}`;
    await import(dataUrl);
  } else {
    console.log(`lo-cli (${activeRuntimeKind()}) — usage:`);
    console.log('  -p "<expr>"                 Evaluate & print expression (.toString() / JSON)');
    console.log('  --loadFromCas=<oci-ref>     Run verified OCI component.v3');
    console.log('  <script.mts>                Strip erasable TS in RAM & execute');
  }
}
