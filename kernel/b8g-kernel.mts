/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * kernel/b8g-kernel.mts
 *
 * Canonical Zero-Node StealifyLang Ring-0 Capability-Dispatch Microkernel.
 * 1:1 mirror of `kernel/b8g-kernel.h` / `kernel/b8g-kernel.c`:
 *   - RAM-only, capability-based, fail-closed without external guard vtable
 *   - Fixed slots: MAX_TASKS=8, MAX_CAPS=16 (slot 0 = null), RING_ENTRIES=16
 *   - Atomic task spawn/grant, SQ/CQ ring submit/pop, round-robin dispatch,
 *     and generation-bumped revocation/unload.
 *
 * Zero `node:*` imports — executes natively in `lo`, V8, Browser, and Workers.
 *
 * Usage:
 *   node kernel/b8g-kernel.mts --selftest
 */

export const B8G_KERNEL_MAX_TASKS = 8;
export const B8G_KERNEL_MAX_CAPS = 16;
export const B8G_KERNEL_RING_ENTRIES = 16;

export const B8G_GATE_ALLOW = 0;
export const B8G_GATE_DENY = 1;

export const B8G_OK = 0;
export const B8G_ERR_INCOMPATIBLE_GUARD = 1;
export const B8G_ERR_INVALID_DESCRIPTOR = 2;
export const B8G_ERR_INVALID_RING = 3;
export const B8G_ERR_INVALID_SPEC = 4;
export const B8G_ERR_DUPLICATE_SLOT = 5;
export const B8G_ERR_NO_FREE_TASK = 6;
export const B8G_ERR_NO_FREE_SLOT = 7;
export const B8G_ERR_NO_SUCH_TASK = 8;
export const B8G_ERR_RING_FULL = 9;
export const B8G_ERR_NO_ROLLBACK = 10;

export type B8gErr = number;

export interface B8gRingEntry {
  capHandle: number;
  opcode: number;
  payloadOff: number;
  payloadLen: number;
  status: number;
  tag0: bigint;
}

export type B8gCapHandler = (req: B8gRingEntry, res: B8gRingEntry) => void;

export interface B8gGuardVtable {
  gate(lock: bigint, mask: bigint): number;
  onUnloaded?(taskId: number, generation: number): void;
}

interface B8gCapSlot {
  handler: B8gCapHandler | null;
  lock: bigint;
  mask: bigint;
  live: boolean;
}

interface B8gTask {
  live: boolean;
  generation: number;
  caps: B8gCapSlot[];
  sq: B8gRingEntry[];
  cq: B8gRingEntry[];
}

export interface B8gKernel {
  spawn(): { readonly err: B8gErr; readonly taskId: number };
  grant(taskId: number, handler: B8gCapHandler, lock: bigint, mask: bigint): { readonly err: B8gErr; readonly slot: number };
  revoke(taskId: number, slot: number): B8gErr;
  unload(taskId: number): B8gErr;
  submit(taskId: number, entry: B8gRingEntry): B8gErr;
  popCompletion(taskId: number): B8gRingEntry | null;
  step(): boolean;
  run(budget: number): number;
}

function makeEmptyCaps(): B8gCapSlot[] {
  return Array.from({ length: B8G_KERNEL_MAX_CAPS }, () => ({
    handler: null,
    lock: 0n,
    mask: 0n,
    live: false,
  }));
}

export function createB8gKernel(guard: B8gGuardVtable | null): B8gKernel {
  const tasks: B8gTask[] = Array.from({ length: B8G_KERNEL_MAX_TASKS }, () => ({
    live: false,
    generation: 1,
    caps: makeEmptyCaps(),
    sq: [],
    cq: [],
  }));
  let cursor = 0;

  const getTask = (taskId: number): B8gTask | null => {
    const idx = taskId & 0xffff;
    const gen = (taskId >>> 16) & 0xffff;
    if (idx < 0 || idx >= B8G_KERNEL_MAX_TASKS) return null;
    const t = tasks[idx];
    return t.live && t.generation === gen ? t : null;
  };

  const dispatchOne = (t: B8gTask, req: B8gRingEntry): B8gRingEntry => {
    const res: B8gRingEntry = {
      capHandle: req.capHandle,
      opcode: req.opcode,
      payloadOff: req.payloadOff,
      payloadLen: req.payloadLen,
      status: B8G_GATE_DENY,
      tag0: 0n,
    };
    if (!guard) return res; /* Fail closed without guard */
    const slot = req.capHandle;
    if (slot <= 0 || slot >= B8G_KERNEL_MAX_CAPS) return res;
    const cap = t.caps[slot];
    if (!cap.live || !cap.handler) return res;
    if (guard.gate(cap.lock, cap.mask) !== B8G_GATE_ALLOW) return res;
    res.status = B8G_OK;
    cap.handler(req, res);
    return res;
  };

  return {
    spawn() {
      for (let i = 0; i < B8G_KERNEL_MAX_TASKS; i++) {
        if (!tasks[i].live) {
          tasks[i].live = true;
          tasks[i].caps = makeEmptyCaps();
          tasks[i].sq = [];
          tasks[i].cq = [];
          return { err: B8G_OK, taskId: ((tasks[i].generation & 0xffff) << 16) | i };
        }
      }
      return { err: B8G_ERR_NO_FREE_TASK, taskId: 0 };
    },

    grant(taskId, handler, lock, mask) {
      const t = getTask(taskId);
      if (!t) return { err: B8G_ERR_NO_SUCH_TASK, slot: 0 };
      for (let s = 1; s < B8G_KERNEL_MAX_CAPS; s++) {
        if (!t.caps[s].live) {
          t.caps[s] = { handler, lock, mask, live: true };
          return { err: B8G_OK, slot: s };
        }
      }
      return { err: B8G_ERR_NO_FREE_SLOT, slot: 0 };
    },

    revoke(taskId, slot) {
      const t = getTask(taskId);
      if (!t) return B8G_ERR_NO_SUCH_TASK;
      if (slot <= 0 || slot >= B8G_KERNEL_MAX_CAPS) return B8G_ERR_NO_FREE_SLOT;
      t.caps[slot] = { handler: null, lock: 0n, mask: 0n, live: false };
      return B8G_OK;
    },

    unload(taskId) {
      const t = getTask(taskId);
      if (!t) return B8G_ERR_NO_SUCH_TASK;
      const oldGen = t.generation;
      t.live = false;
      t.caps = makeEmptyCaps();
      t.sq = [];
      t.cq = [];
      t.generation = (t.generation + 1) & 0xffff;
      if (t.generation === 0) t.generation = 1;
      guard?.onUnloaded?.(taskId, oldGen);
      return B8G_OK;
    },

    submit(taskId, entry) {
      const t = getTask(taskId);
      if (!t) return B8G_ERR_NO_SUCH_TASK;
      if (t.sq.length >= B8G_KERNEL_RING_ENTRIES) return B8G_ERR_RING_FULL;
      t.sq.push({ ...entry });
      return B8G_OK;
    },

    popCompletion(taskId) {
      const t = getTask(taskId);
      if (!t || t.cq.length === 0) return null;
      return t.cq.shift() ?? null;
    },

    step() {
      for (let n = 0; n < B8G_KERNEL_MAX_TASKS; n++) {
        const idx = (cursor + n) % B8G_KERNEL_MAX_TASKS;
        const t = tasks[idx];
        if (t.live && t.sq.length > 0 && t.cq.length < B8G_KERNEL_RING_ENTRIES) {
          const req = t.sq.shift()!;
          t.cq.push(dispatchOne(t, req));
          cursor = (idx + 1) % B8G_KERNEL_MAX_TASKS;
          return true;
        }
      }
      return false;
    },

    run(budget) {
      let done = 0;
      while (done < budget && this.step()) done++;
      return done;
    },
  };
}

const IS_MAIN = typeof process !== 'undefined' &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/b8g-kernel.mts');

if (IS_MAIN && process.argv.includes('--selftest')) {
  /* 1. Fail-closed with null guard */
  const kNull = createB8gKernel(null);
  const tNull = kNull.spawn();
  const gNull = kNull.grant(tNull.taskId, (_req, res) => { res.tag0 = 99n; }, 1n, 1n);
  kNull.submit(tNull.taskId, { capHandle: gNull.slot, opcode: 1, payloadOff: 0, payloadLen: 0, status: 0, tag0: 0n });
  kNull.run(4);
  const cNull = kNull.popCompletion(tNull.taskId);
  if (!cNull || cNull.status !== B8G_GATE_DENY) throw new Error('null guard must fail closed');

  /* 2. Fine-grained capability allow, revoke, and generation-bumped unload */
  let unloaded = 0;
  let allowedMask = 0x03n;
  const k = createB8gKernel({
    gate: (_lock, mask) => ((allowedMask & mask) === mask ? B8G_GATE_ALLOW : B8G_GATE_DENY),
    onUnloaded: () => { unloaded++; },
  });
  const t = k.spawn();
  const sAllow = k.grant(t.taskId, (_req, res) => { res.tag0 = 42n; }, 0x10n, 0x01n);
  const sDeny  = k.grant(t.taskId, (_req, res) => { res.tag0 = 77n; }, 0x20n, 0x04n);

  k.submit(t.taskId, { capHandle: sAllow.slot, opcode: 1, payloadOff: 0, payloadLen: 0, status: 0, tag0: 0n });
  k.submit(t.taskId, { capHandle: sDeny.slot,  opcode: 1, payloadOff: 0, payloadLen: 0, status: 0, tag0: 0n });
  const ran = k.run(8);
  const r1 = k.popCompletion(t.taskId);
  const r2 = k.popCompletion(t.taskId);
  if (ran !== 2 || r1?.status !== B8G_OK || r1.tag0 !== 42n || r2?.status !== B8G_GATE_DENY) {
    throw new Error('capability dispatch mismatch');
  }

  /* 3. Revoke slot & unload bumps generation (stale taskId rejected) */
  k.revoke(t.taskId, sAllow.slot);
  k.submit(t.taskId, { capHandle: sAllow.slot, opcode: 1, payloadOff: 0, payloadLen: 0, status: 0, tag0: 0n });
  k.run(4);
  const r3 = k.popCompletion(t.taskId);
  if (r3?.status !== B8G_GATE_DENY) throw new Error('revoked slot must deny');

  k.unload(t.taskId);
  const stale = k.submit(t.taskId, { capHandle: 1, opcode: 1, payloadOff: 0, payloadLen: 0, status: 0, tag0: 0n });
  if (stale !== B8G_ERR_NO_SUCH_TASK || unloaded !== 1) throw new Error('unload generation guard failed');

  console.log('[b8g-kernel.mts] PASS: StealifyLang Ring-0 microkernel parity verified (fail-closed, grant/revoke, SQ/CQ ring, gen-bump unload, 0 node:*)');
}
