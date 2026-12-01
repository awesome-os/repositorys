/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sandbox-node — Execute AI-generated Node/JS code inside a native-ai-sandbox.
 *
 * Usage:
 *   node sandbox-node.mts -e "fs.writeFileSync('/hi.txt', 'ok'); console.log(fs.readFileSync('/hi.txt', 'utf8'))"
 *   node sandbox-node.mts <script.js>
 */
import { readFileSync } from 'node:fs';
import { Sandbox, type SandboxPolicy } from './index.mts';

export async function runSandboxedNode(code: string, lattice?: SandboxPolicy) {
  const sb = await Sandbox.create({ lattice });
  return { sandbox: sb, result: sb.runJs(code) };
}

const isMain = process.argv[1]?.endsWith('sandbox-node.mts');
if (isMain) {
  const args = process.argv.slice(2);
  let code = '';
  let readOnly = false;
  for (let i = 0; i < args.length; i++) {
    if (args[i] === '--read-only') {
      readOnly = true;
    } else if (args[i] === '-e' && args[i + 1]) {
      code = args[++i];
    } else if (!args[i].startsWith('-')) {
      code = readFileSync(args[i], 'utf8');
    }
  }
  if (!code) {
    console.error('Usage: sandbox-node [--read-only] -e "<code>" | <file.js>');
    process.exit(1);
  }
  const { result } = await runSandboxedNode(code, { readOnly });
  if (result.stdout) process.stdout.write(result.stdout);
  if (result.stderr) process.stderr.write(result.stderr);
  process.exit(result.ok ? 0 : 1);
}
