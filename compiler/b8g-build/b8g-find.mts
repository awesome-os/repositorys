/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/b8g-build/b8g-find.mts <file.b8g> [pattern] [--kind=bin|txt|exe|vol] */
import { loadB8gVolume } from './b8g-core.mts';

const file = process.argv[2];
const pat = (process.argv[3] && !process.argv[3].startsWith('--') ? process.argv[3] : '').toLowerCase();
const kindArg = process.argv.find((a) => a.startsWith('--kind='))?.slice(7);
if (!file) { console.error('usage: b8g-find <file.b8g> [pattern] [--kind=exe]'); process.exit(1); }

let hits = 0;
for (const e of loadB8gVolume(file, true)) {
  if (kindArg && e.kind !== kindArg) continue;
  if (pat && !e.path.toLowerCase().includes(pat)) continue;
  console.log(`${e.kind}  ${e.size}B  ${e.path}`);
  hits++;
}
if (hits === 0) process.exit(1);
