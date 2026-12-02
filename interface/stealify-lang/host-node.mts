/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/host-node.mts
 *
 * Single centralized Node.js host adapter for `interface/stealify-lang/`.
 *
 * ALL `node:*` built-in imports inside `interface/stealify-lang/` live exclusively
 * here so swapping the underlying host runtime (Node.js fork, `b8g-boot`, WASI,
 * or browser shim) requires editing only this single module.
 */
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readdirSync, readFileSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export {
  assert,
  createHash,
  createRequire,
  dirname,
  execFileSync,
  existsSync,
  fileURLToPath,
  join,
  mkdirSync,
  readdirSync,
  readFileSync,
  resolve,
  spawn,
  writeFileSync,
};

export function dirOf(importMetaUrl: string): string {
  return dirname(fileURLToPath(importMetaUrl));
}

export function sha512Hex(data: string | Uint8Array): string {
  return createHash('sha512').update(data).digest('hex');
}
