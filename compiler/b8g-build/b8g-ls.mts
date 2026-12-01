/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/b8g-build/b8g-ls.mts <file.b8g> [-r|--recursive] */
import { loadB8gVolume } from './b8g-core.mts';

const file = process.argv[2];
const rec = process.argv.includes('-r') || process.argv.includes('--recursive');
if (!file) { console.error('usage: b8g-ls <file.b8g> [-r]'); process.exit(1); }

console.log('KIND  SIZE      OFFSET      NAME');
for (const e of loadB8gVolume(file, rec)) {
  const off = '0x' + e.offset.toString(16).padStart(6, '0');
  console.log(`${e.kind.padEnd(5)} ${String(e.size).padEnd(9)} ${off.padEnd(11)} ${e.path}`);
}
