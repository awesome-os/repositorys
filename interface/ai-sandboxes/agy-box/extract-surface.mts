/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/ai-sandboxes/agy-box/extract-surface.mts
 *
 * Builds `seed/agy-surface.json` — the complete *public* CLI/TUI interface surface of the
 * unmodified agy seed, from two black-box sources only:
 *   1. Published docs (`seed/docs/*.md`, fetched from antigravity.google/docs/*.md)
 *   2. Runtime observation (`seed/cli/*.txt` = documented `--help` output,
 *      `seed/syscall-profile.json` = strace, `seed/tui-protocol.json` = PTY capture)
 *
 * Run: node interface/ai-sandboxes/agy-box/extract-surface.mts
 */
import { readFileSync, writeFileSync, readdirSync } from '../../stealify-lang/host-node.mts';

const SEED = new URL('./seed/', import.meta.url);
const read = (rel: string): string => readFileSync(new URL(rel, SEED), 'utf8') as string;

type Row = string[];

/** Parse the first markdown table after `heading` (until the next heading of same/higher level). */
function tableAfter(md: string, heading: string): Row[] {
  const lines = md.split(/\r?\n/);
  const start = lines.findIndex((l) => l.trim() === heading);
  if (start < 0) return [];
  const level = heading.match(/^#+/)?.[0].length ?? 2;
  const rows: Row[] = [];
  for (let i = start + 1; i < lines.length; i++) {
    const l = lines[i];
    const h = l.match(/^(#+)\s/);
    if (h && h[1].length <= level) break;
    if (!l.trim().startsWith('|')) continue;
    if (/^\|\s*-{3}/.test(l.trim())) continue;
    rows.push(
      l.trim().replace(/^\||\|$/g, '').split(/(?<!\\)\|/).map((c) => c.trim()),
    );
  }
  return rows.slice(1); // drop header row
}

const clean = (s: string): string =>
  s.replace(/\*\*/g, '').replace(/`/g, '').replace(/\[([^\]]+)\]\(\/?[^)]+\)/g, '$1').replace(/\\([|\[\]_\-])/g, '$1').trim();

/** Re-join cells that were split by a literal `|` inside inline code (e.g. `/copy [n|btw]`). */
const fit = (r: Row, n: number): Row => (r.length > n ? [r.slice(0, r.length - n + 1).join('|'), ...r.slice(r.length - n + 1)] : r);

function allTablesUnder(md: string, heading: string): Row[] {
  const lines = md.split(/\r?\n/);
  const start = lines.findIndex((l) => l.trim() === heading);
  if (start < 0) return [];
  const subs = lines.slice(start + 1).filter((l) => /^###\s/.test(l));
  const out: Row[] = [];
  for (const s of subs) {
    const idx = lines.indexOf(s);
    if (idx > start && lines.slice(start + 1, idx).some((l) => /^##\s/.test(l))) break;
    for (const r of tableAfter(md, s.trim())) out.push([s.replace(/^###\s/, '').trim(), ...r]);
  }
  return out;
}

/** Parse Go-flag style `--help` output: `  --name   description (default x)` */
function parseFlags(txt: string): { flag: string; description: string; default?: string }[] {
  const out: { flag: string; description: string; default?: string }[] = [];
  for (const l of txt.split(/\r?\n/)) {
    const m = l.match(/^\s{2}(-{1,2}[\w-]+)\s{2,}(.*)$/);
    if (!m) continue;
    const def = m[2].match(/\(default ([^)]*)\)\s*$/)?.[1];
    out.push({ flag: m[1], description: m[2].replace(/\s*\(default [^)]*\)\s*$/, ''), ...(def !== undefined ? { default: def } : {}) });
  }
  return out;
}

function parseSubcommands(txt: string): { name: string; description: string }[] {
  const out: { name: string; description: string }[] = [];
  let on = false;
  for (const l of txt.split(/\r?\n/)) {
    if (/^(Available subcommands|Commands):/.test(l)) { on = true; continue; }
    if (on) {
      const m = l.match(/^\s{2}(\S[^\s]*(?:\s\S+)*?)\s{2,}(.*)$/);
      if (m) out.push({ name: m[1], description: m[2] });
      else if (l.trim() === '') on = out.length === 0;
    }
  }
  return out;
}

const ref = read('docs/cli-reference.md');
const cliFiles = readdirSync(new URL('cli/', SEED)) as string[];
const help: Record<string, string> = {};
for (const f of cliFiles) help[f.replace(/\.txt$/, '')] = read(`cli/${f}`);

const slash = tableAfter(ref, '## Core slash commands').map((r) => fit(r, 4)).map(([cmd, category, alias, purpose]) => ({
  command: clean(cmd), category: clean(category), alias: clean(alias ?? '') === '—' ? [] : clean(alias ?? '').split(/,\s*/).filter(Boolean), purpose: clean(purpose ?? ''),
}));

const keybindings = allTablesUnder(ref, '## Default keybindings').map(([group, keys, action, ...rest]) => ({
  group, keys: clean(keys), action: clean([action, ...rest].join(' | ')),
}));

const settings = tableAfter(ref, '## Configuration keys (`settings.json`)').map(([key, type, def, desc]) => ({
  key: clean(key), type: clean(type ?? ''), default: clean(def ?? ''), description: clean(desc ?? ''),
}));

const subcommands: Record<string, unknown> = {};
for (const s of parseSubcommands(help.root ?? '')) {
  const name = s.name.split(' ')[0];
  const verbs = Object.keys(help).filter((k) => k.startsWith(`${name}-`)).map((k) => ({
    verb: k.slice(name.length + 1), flags: parseFlags(help[k]), usage: help[k].match(/^Usage:.*$/m)?.[0] ?? '',
  }));
  subcommands[name] = {
    description: s.description,
    usage: help[name]?.match(/^Usage:.*$/m)?.[0] ?? '',
    flags: parseFlags(help[name] ?? ''),
    commands: parseSubcommands(help[name] ?? ''),
    verbs,
  };
}

const surface = {
  $schema: 'agy-surface.v1',
  seed: JSON.parse(read('linux_amd64_musl.manifest.json')),
  version: (help.version ?? '').trim(),
  sources: {
    docs: (readdirSync(new URL('docs/', SEED)) as string[]).map((f) => `https://antigravity.google/docs/${f.replace(/\.md$/, '').replace(/-/g, '/')}.md`),
    runtime: ['cli/*.txt (--help)', 'syscall-profile.json (strace -ff)', 'tui-protocol.json (PTY capture)'],
  },
  cli: { flags: parseFlags(help.root ?? ''), subcommands },
  tui: {
    slashCommands: slash,
    keybindings,
    terminal: JSON.parse(read('tui-protocol.json')),
  },
  settings,
  programmatic: {
    acp: 'agy acp --stdio  → Agent Client Protocol JSON-RPC over stdio (process-per-session optional)',
    streamJson: 'agy -p --input-format stream-json --output-format stream-json  → NDJSON turns over stdin/stdout',
    mcp: 'agy mcp add <name> <cmd|url>  → stdio or http MCP servers (tools injected into agent)',
  },
  os: JSON.parse(read('syscall-profile.json')),
};

writeFileSync(new URL('agy-surface.json', SEED), JSON.stringify(surface, null, 2));
console.log(
  `[agy-surface] flags=${surface.cli.flags.length} subcommands=${Object.keys(subcommands).length} ` +
  `slash=${slash.length} keys=${keybindings.length} settings=${settings.length} ` +
  `syscalls=${surface.os.syscall_kinds}`,
);
