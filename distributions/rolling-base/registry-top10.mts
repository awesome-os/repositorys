/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/rolling-base/registry-top10.mts
 *
 * Wave 2 — Top-10 Foundational Packages across 10 Registries (100 Canonical Pins)
 * mapped through `specifier-protocol.mts` into valid SemVer 2.0.0 BlastTriplets
 * (`0.0.0-<inc>+<abi12>.<ast12>.<src12>`) backed by `awesome-os/awesome-oci`.
 *
 * Usage:
 *   node distributions/rolling-base/registry-top10.mts --selftest
 *   node distributions/rolling-base/registry-top10.mts --emit-lock
 */
import {
  dirOf,
  resolve,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';
import {
  parseSemverTriplet,
} from '../../interface/stealify-lang/blast-triplet.mts';
import {
  parseUnifiedSpecifier,
  type ParsedUnifiedSpecifier,
  type PmEcosystemScheme,
} from '../../interface/stealify-lang/specifier-protocol.mts';

export const REGISTRY_TOP10: Readonly<Record<Exclude<PmEcosystemScheme, 'jsr' | 'uv' | 'dpkg'>, readonly string[]>> = Object.freeze({
  npm:      ['typescript', 'esbuild', 'vite', 'react', 'zod', 'chalk', 'commander', 'undici', 'ws', 'semver'],
  cargo:    ['serde', 'tokio', 'clap', 'anyhow', 'thiserror', 'tracing', 'reqwest', 'hyper', 'rand', 'libc'],
  pypi:     ['numpy', 'requests', 'pydantic', 'fastapi', 'pytest', 'urllib3', 'certifi', 'click', 'packaging', 'typing-extensions'],
  go:       ['golang.org/x/sys', 'golang.org/x/net', 'golang.org/x/crypto', 'golang.org/x/sync', 'golang.org/x/text', 'github.com/spf13/cobra', 'google.golang.org/protobuf', 'gopkg.in/yaml.v3', 'github.com/stretchr/testify', 'go.uber.org/zap'],
  apt:      ['busybox', 'ca-certificates', 'openssl', 'zlib1g', 'curl', 'git', 'sqlite3', 'bash', 'coreutils', 'iproute2'],
  pacman:   ['hyprland', 'waybar', 'kitty', 'mesa', 'vulkan-icd-loader', 'libdrm', 'pipewire', 'wlroots', 'neovim', 'btop'],
  vcpkg:    ['zlib', 'openssl', 'sqlite3', 'curl', 'zstd', 'lz4', 'fmt', 'spdlog', 'nlohmann-json', 'libuv'],
  winget:   ['Microsoft.PowerShell', 'Git.Git', 'GitHub.cli', 'OpenJS.NodeJS', 'LLVM.LLVM', 'QEMU.QEMU', 'Kitware.CMake', 'Ninja-build.Ninja', '7zip.7zip', 'Microsoft.WindowsTerminal'],
  composer: ['symfony/console', 'guzzlehttp/guzzle', 'monolog/monolog', 'psr/log', 'psr/http-message', 'phpunit/phpunit', 'vlucas/phpdotenv', 'nesbot/carbon', 'nikic/php-parser', 'wordpress/core'],
  gem:      ['rake', 'bundler', 'rack', 'json', 'minitest', 'nokogiri', 'activesupport', 'thor', 'faraday', 'rspec'],
});

export interface RegistryTop10Pin {
  readonly ecosystem: string;
  readonly name: string;
  readonly specifier: string;
  readonly semver: string;
  readonly triplet: string;
  readonly ociRef: string;
  readonly shardTag: string;
}

export function buildRegistryTop10Catalog(): readonly RegistryTop10Pin[] {
  const out: RegistryTop10Pin[] = [];
  for (const [eco, pkgs] of Object.entries(REGISTRY_TOP10)) {
    for (const pkg of pkgs) {
      const spec = `${eco}:${pkg}@rolling`;
      const p: ParsedUnifiedSpecifier = parseUnifiedSpecifier(spec);
      out.push({
        ecosystem: eco,
        name: pkg,
        specifier: spec,
        semver: p.semver,
        triplet: p.triplet,
        ociRef: p.ociRef,
        shardTag: p.shardTag,
      });
    }
  }
  return Object.freeze(out);
}

const HERE = dirOf(import.meta.url);
const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/registry-top10.mts');

if (IS_MAIN) {
  const catalog = buildRegistryTop10Catalog();
  if (process.argv.includes('--emit-lock')) {
    const outPath = resolve(HERE, 'registry-top10.lock.json');
    const payload = {
      schemaVersion: 1,
      versioning: '0.0.0-<inc>+<abi12>.<ast12>.<src12>',
      registry: 'ghcr.io/awesome-os/awesome-oci',
      ecosystems: Object.keys(REGISTRY_TOP10).length,
      totalPins: catalog.length,
      pins: catalog,
    };
    writeFileSync(outPath, `${JSON.stringify(payload, null, 2)}\n`);
    console.log(`[registry-top10.mts] EMITTED ${catalog.length} pins across ${payload.ecosystems} registries -> ${outPath}`);
  } else if (process.argv.includes('--selftest')) {
    if (catalog.length !== 100) throw new Error(`Expected 100 pins, got ${catalog.length}`);
    for (const pin of catalog) {
      const parsed = parseSemverTriplet(pin.semver);
      if (!parsed || parsed.triplet !== pin.triplet || parsed.inc !== 1) {
        throw new Error(`Invalid SemVer triplet for ${pin.specifier}: ${pin.semver}`);
      }
    }
    console.log(
      `[registry-top10.mts] PASS: ${catalog.length}/100 pins across 10 registries verified ` +
      `(sample: ${catalog[0].specifier} -> ${catalog[0].semver})`,
    );
  }
}
