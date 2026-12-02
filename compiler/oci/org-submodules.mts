/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/oci/org-submodules.mts
 *
 * Gitignored Local GitHub Org Mirror (`submodules/*`) & Per-Repo Split Auditor
 * for `awesome-os/*` (skips `repositorys` itself + `lemanschik.com`).
 *
 * Keeps `awesome-os/repositorys` clean and lightweight on GitHub (`.gitignore: submodules/`)
 * while giving instant side-by-side local access to every active `awesome-os/*` repo.
 *
 * Usage:
 *   node compiler/oci/org-submodules.mts --selftest
 *   node compiler/oci/org-submodules.mts --sync
 *   node compiler/oci/org-submodules.mts --audit
 *   node compiler/oci/org-submodules.mts --issues
 */
import {
  dirOf,
  execFileSync,
  existsSync,
  join,
  mkdirSync,
  resolve,
} from '../../interface/stealify-lang/host-node.mts';

export const ORG_OWNER = 'awesome-os';
export const SKIP_REPOS = new Set<string>(['repositorys', 'lemanschik.com']);

export type RepoTier = 'tier1-core' | 'tier2-ecosystem' | 'tier3-stub-candidate';

const TIER1 = new Set<string>([
  'awesome-os',
  'awesome-oci',
  'win-omarchy',
  'awesome-os.github.io',
]);

const TIER3 = new Set<string>([
  'aos-desktop',
  'aos-inceptum',
  'aos-vm',
  'aos-vm-demos',
  'blog',
  'legacy-ecosystem-alignment-interfaces',
  'desktop',
  'holo-v11',
]);

export interface OrgRepoInfo {
  readonly name: string;
  readonly diskUsage: number;
  readonly description: string;
}

export function classifyRepoTier(name: string): RepoTier {
  if (TIER1.has(name)) return 'tier1-core';
  if (TIER3.has(name)) return 'tier3-stub-candidate';
  return 'tier2-ecosystem';
}

export function filterOrgRepos(repos: readonly OrgRepoInfo[]): OrgRepoInfo[] {
  return repos
    .filter((r) => !SKIP_REPOS.has(r.name))
    .sort((a, b) => a.name.localeCompare(b.name));
}

const REPO_ROOT = resolve(dirOf(import.meta.url), '..', '..');
const SUBMODULES_DIR = join(REPO_ROOT, 'submodules');
const LOCAL_FORGE_BARE = 'E:\\awesome-os.git';
const WORKTREES_ROOT = 'E:\\awesome-os.worktrees';

function materializeWorktrees(): void {
  if (!existsSync(LOCAL_FORGE_BARE)) {
    throw new Error(`Local bare forge not found: ${LOCAL_FORGE_BARE}`);
  }
  mkdirSync(WORKTREES_ROOT, { recursive: true });
  const rawRefs = (execFileSync(
    'git',
    ['-C', LOCAL_FORGE_BARE, 'for-each-ref', '--format=%(refname:short)', 'refs/heads/org/'],
    { encoding: 'utf8' },
  ) as string).trim().split(/\r?\n/).filter(Boolean);

  let created = 0;
  let existing = 0;
  let skipped = 0;

  for (const ref of rawRefs) {
    const name = ref.slice('org/'.length);
    if (classifyRepoTier(name) === 'tier3-stub-candidate' || name === 'upstream-mirrors') {
      skipped++;
      continue;
    }
    const wtDir = join(WORKTREES_ROOT, name);
    if (existsSync(join(wtDir, '.git'))) {
      existing++;
      continue;
    }
    try {
      execFileSync('git', ['-C', LOCAL_FORGE_BARE, 'worktree', 'add', wtDir, ref], { stdio: 'ignore' });
      try { execFileSync('scalar', ['register', wtDir], { stdio: 'ignore' }); } catch { /* scalar optional */ }
      created++;
    } catch {
      skipped++;
    }
  }
  console.log(
    `[org-submodules] WORKTREES -> ${WORKTREES_ROOT} (created=${created}, existing=${existing}, skipped=${skipped})`,
  );
}

function pushAllToLocalForge(includeMirrors = false): void {
  if (!existsSync(LOCAL_FORGE_BARE)) {
    throw new Error(`Local bare forge not found: ${LOCAL_FORGE_BARE}`);
  }
  const repos = fetchActiveOrgRepos();
  let pushed = 0;
  let skipped = 0;
  for (const r of repos) {
    if (!includeMirrors && r.name === 'upstream-mirrors') { skipped++; continue; }
    const url = `https://github.com/${ORG_OWNER}/${r.name}.git`;
    try {
      execFileSync(
        'git',
        ['-C', LOCAL_FORGE_BARE, 'fetch', '--no-tags', '--force', url, `HEAD:refs/heads/org/${r.name}`],
        { stdio: 'ignore' },
      );
      pushed++;
    } catch {
      skipped++;
    }
  }
  console.log(`[org-submodules] FORGE SYNC -> ${LOCAL_FORGE_BARE} (pushed=${pushed}, skipped=${skipped})`);
}

function fetchActiveOrgRepos(): OrgRepoInfo[] {
  const raw = execFileSync(
    'gh',
    ['repo', 'list', ORG_OWNER, '--no-archived', '--limit', '100', '--json', 'name,diskUsage,description'],
    { encoding: 'utf8' },
  ) as string;
  return filterOrgRepos(JSON.parse(raw) as OrgRepoInfo[]);
}

function syncAll(): void {
  mkdirSync(SUBMODULES_DIR, { recursive: true });
  const repos = fetchActiveOrgRepos();
  let cloned = 0;
  let updated = 0;
  let emptySkipped = 0;

  for (const r of repos) {
    const targetDir = join(SUBMODULES_DIR, r.name);
    const url = `https://github.com/${ORG_OWNER}/${r.name}.git`;
    if (existsSync(join(targetDir, '.git'))) {
      try {
        execFileSync('git', ['-C', targetDir, 'fetch', '--depth=1', 'origin'], { stdio: 'ignore' });
        updated++;
      } catch {
        emptySkipped++;
      }
    } else {
      try {
        execFileSync('git', ['clone', '--depth=1', '--quiet', url, targetDir], { stdio: 'ignore' });
        cloned++;
      } catch {
        emptySkipped++;
      }
    }
  }
  console.log(
    `[org-submodules] SYNC DONE -> submodules/ (total=${repos.length}, cloned=${cloned}, updated=${updated}, empty=${emptySkipped})`,
  );
}

function auditAll(): void {
  const repos = fetchActiveOrgRepos();
  console.log(`[org-submodules] AUDIT (${repos.length} active repos, skipping: ${[...SKIP_REPOS].join(', ')})`);
  console.log('REPO'.padEnd(38) + 'TIER'.padEnd(22) + 'KB'.padStart(8) + '  LOCAL'.padEnd(10) + 'STATUS');
  for (const r of repos) {
    const tier = classifyRepoTier(r.name);
    const targetDir = join(SUBMODULES_DIR, r.name);
    const mounted = existsSync(join(targetDir, '.git'));
    let status = mounted ? 'clean' : 'not-synced';
    if (mounted) {
      try {
        const st = (execFileSync('git', ['-C', targetDir, 'status', '--short'], { encoding: 'utf8' }) as string).trim();
        if (st.length > 0) status = `dirty(${st.split(/\r?\n/).length})`;
      } catch {
        status = 'empty';
      }
    }
    console.log(
      r.name.padEnd(38) +
      tier.padEnd(22) +
      String(r.diskUsage).padStart(8) +
      (mounted ? '  YES' : '  NO').padEnd(10) +
      status,
    );
  }
}

function listOrgIssues(): void {
  const repos = fetchActiveOrgRepos().filter((r) => classifyRepoTier(r.name) !== 'tier3-stub-candidate');
  console.log(`[org-submodules] OPEN GITHUB ISSUES ACROSS ACTIVE ORG REPOS`);
  for (const r of repos) {
    try {
      const raw = execFileSync(
        'gh',
        ['issue', 'list', '-R', `${ORG_OWNER}/${r.name}`, '--state', 'open', '--limit', '20', '--json', 'number,title'],
        { encoding: 'utf8' },
      ) as string;
      const issues = JSON.parse(raw) as Array<{ number: number; title: string }>;
      if (issues.length > 0) {
        console.log(`\n## ${ORG_OWNER}/${r.name} (${issues.length} open)`);
        for (const it of issues) console.log(`  #${it.number}  ${it.title}`);
      }
    } catch { /* ignore repos with issues disabled */ }
  }
}

const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/org-submodules.mts');

if (IS_MAIN) {
  const args = process.argv.slice(2);
  if (args.includes('--selftest')) {
    const sample: OrgRepoInfo[] = [
      { name: 'repositorys', diskUsage: 900, description: 'self' },
      { name: 'lemanschik.com', diskUsage: 1500, description: 'personal' },
      { name: 'win-omarchy', diskUsage: 10, description: 'product' },
      { name: 'aos-desktop', diskUsage: 0, description: 'stub' },
      { name: 'chromium-baseline', diskUsage: 255, description: 'v8' },
    ];
    const filtered = filterOrgRepos(sample);
    if (filtered.some((r) => r.name === 'repositorys' || r.name === 'lemanschik.com')) {
      throw new Error('SKIP_REPOS failed to exclude repositorys/lemanschik.com');
    }
    if (classifyRepoTier('win-omarchy') !== 'tier1-core') throw new Error('tier1 mismatch');
    if (classifyRepoTier('aos-desktop') !== 'tier3-stub-candidate') throw new Error('tier3 mismatch');
    if (classifyRepoTier('chromium-baseline') !== 'tier2-ecosystem') throw new Error('tier2 mismatch');
    console.log(`[org-submodules.mts] PASS: skip=[${[...SKIP_REPOS].join(',')}] tiers verified`);
  } else if (args.includes('--sync')) {
    syncAll();
  } else if (args.includes('--audit')) {
    auditAll();
  } else if (args.includes('--worktrees')) {
    materializeWorktrees();
  } else if (args.includes('--push-forge')) {
    pushAllToLocalForge(args.includes('--include-mirrors'));
  } else if (args.includes('--issues')) {
    listOrgIssues();
  } else {
    auditAll();
  }
}
