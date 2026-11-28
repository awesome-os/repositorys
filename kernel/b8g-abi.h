/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-abi.h - B8G Kernel: Interface Dispatch Table Based ABI, versioned by ABI magic.
 *
 * This is the single header everything links against. Components never link
 * against host engine symbols (libv8, libnode, other components). They export
 * exactly one descriptor symbol and receive all authority through injected
 * dispatch tables (capability injection, zero ambient authority).
 *
 * Contents
 *   1. Component ABI v2   - wire/binary compatible with the frozen
 *                           `holo-abi-golden.v1` contract (abi-golden.json):
 *                           type tags, fast/slow call descriptors, the
 *                           `component_api_t` dispatch table, capability refs,
 *                           the 'LOAB' module descriptor and COMPONENT_MODULE().
 *   2. Versioned vtables  - the 32-byte append-only `B8gAbiHeader` ("B8G3",
 *                           0x42384733) that prefixes every native B8G vtable.
 *   3. Compatibility probes - inline version / slot / descriptor checks.
 *
 * Companion header: b8g-abi.hpp (zero-overhead C++ wrapper).
 *
 * Compatibility rules
 *   - Every name, value and layout of sections 1 and 2 is unchanged from the
 *     previous implementation; old includes keep working via compat/.
 *   - Tables are append-only. New slots go at the tail; existing slots are
 *     never reordered, removed or re-typed (deprecated slots stay as stubs).
 *
 * C11 / C++11, freestanding-friendly (only <stdbool.h>, <stddef.h>, <stdint.h>).
 */
#ifndef B8G_KERNEL_ABI_H
#define B8G_KERNEL_ABI_H

/* Same guard as the previous b8g_abi.h / binding.h so mixing old and new
 * includes in one translation unit never redefines anything. */
#ifndef AWESOME_OS_COMPONENT_BINDING_H
#define AWESOME_OS_COMPONENT_BINDING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* ========================================================================== */
/* 0. Export / visibility                                                     */
/* ========================================================================== */

#if defined(_WIN32) || defined(__CYGWIN__)
#define COMPONENT_EXPORT __declspec(dllexport)
#define COMPONENT_IMPORT __declspec(dllimport)
#elif defined(__GNUC__) || defined(__clang__)
#define COMPONENT_EXPORT __attribute__((visibility("default")))
#define COMPONENT_IMPORT
#else
#define COMPONENT_EXPORT
#define COMPONENT_IMPORT
#endif

#define COMPONENT_API_VERSION 2
#define COMPONENT_EXPORT_API COMPONENT_EXPORT

#ifdef __cplusplus
#define COMPONENT_EXTERN_C extern "C"
extern "C" {
#else
#define COMPONENT_EXTERN_C
#endif

/* ========================================================================== */
/* 1. Component ABI v2                                                        */
/* ========================================================================== */

/* Type tags: drive fast-call register assignment and generic marshalling. */
typedef enum component_type {
  COMPONENT_TYPE_VOID = 0,
  COMPONENT_TYPE_BOOL,
  COMPONENT_TYPE_I8,
  COMPONENT_TYPE_U8,
  COMPONENT_TYPE_I16,
  COMPONENT_TYPE_U16,
  COMPONENT_TYPE_I32,
  COMPONENT_TYPE_U32,
  COMPONENT_TYPE_I64,
  COMPONENT_TYPE_U64,
  COMPONENT_TYPE_F32,
  COMPONENT_TYPE_F64,
  COMPONENT_TYPE_POINTER,
  COMPONENT_TYPE_BUFFER,
  COMPONENT_TYPE_STRING,
  COMPONENT_TYPE_U32ARRAY,
  COMPONENT_TYPE_CAPABILITY = 16,  /* component_cap_ref_t                    */
  COMPONENT_TYPE_PROMISE_CAP = 17  /* pipelined (not yet resolved) capability */
} component_type_t;

/* Opaque handles, owned by the host. */
typedef struct component_env component_env_t;
typedef struct component_module component_module_t;
typedef struct component_args component_args_t;
typedef struct component_async_work component_async_work_t;

/* Slow-path callback signatures. */
typedef void (*component_callback_fn)(component_args_t *args);
typedef void (*component_getter_fn)(component_args_t *args);
typedef void (*component_setter_fn)(component_args_t *args);
typedef void (*component_async_execute_fn)(void *data);
typedef void (*component_async_complete_fn)(component_env_t *env, int status,
                                            void *data);

/* Fast-call string view. */
struct component_fast_string {
  const char *data;
  uint32_t length;
};
typedef struct component_fast_string component_fast_string_t;
typedef struct component_fast_string component_fast_string;

/* Dual-path method descriptor: `fast_fn` is jumped to directly when argument
 * types match `param_types`; `slow_fn` handles warmup, polymorphic calls,
 * coercion, exceptions and remote proxies. */
typedef struct component_fast_call_def {
  const char *name;
  void *fast_fn;
  component_callback_fn slow_fn;
  component_type_t return_type;
  uint8_t param_count;
  const component_type_t *param_types;
  bool has_receiver;
} component_fast_call_def_t;

/* Dual-path property descriptor. */
typedef struct component_fast_prop_def {
  const char *name;
  void *fast_getter;
  component_getter_fn slow_getter;
  void *fast_setter;
  component_setter_fn slow_setter;
  component_type_t prop_type;
} component_fast_prop_def_t;

/* Zero-copy buffer view. */
typedef struct component_buffer_info {
  void *data;
  size_t length;
} component_buffer_info_t;

/* Capability reference. Local or remote, always passed by value. */
#define COMPONENT_CAP_FLAG_PIPELINED 0x1u
#define COMPONENT_CAP_FLAG_REVOKED 0x2u

typedef struct component_cap_ref {
  uint64_t instance_id;  /* owning instance / node (0 = local)              */
  uint64_t export_id;    /* slot in the owner's reference table             */
  uint32_t interface_id; /* hash/signature of the exported interface        */
  uint32_t flags;        /* COMPONENT_CAP_FLAG_*                            */
} component_cap_ref_t;

/* Per-session capability table, injected by the host. */
typedef struct component_cap_table {
  component_module_t *(*resolve_cap)(component_env_t *env, component_cap_ref_t ref);
  component_cap_ref_t (*export_cap)(component_env_t *env, component_module_t *mod);
  void (*release_cap)(component_env_t *env, uint64_t export_id);
} component_cap_table_t;

/* Host dispatch table. Append-only: v1 slots, then v2 capability slots. */
typedef struct component_api {
  uint32_t version; /* COMPONENT_API_VERSION of the providing host */

  /* --- v1: modules, methods, properties, constants --- */
  component_module_t *(*create_module)(component_env_t *env, const char *name);
  void (*set_submodule)(component_module_t *target, const char *name, component_module_t *submod);
  void (*set_method)(component_module_t *mod, const char *name, component_callback_fn fn);
  void (*set_fast_method)(component_module_t *mod, const component_fast_call_def_t *def);
  void (*set_prop)(component_module_t *mod, const char *name, component_getter_fn getter, component_setter_fn setter);
  void (*set_fast_prop)(component_module_t *mod, const component_fast_prop_def_t *def);
  void (*set_constant_i32)(component_module_t *mod, const char *name, int32_t val);
  void (*set_constant_u32)(component_module_t *mod, const char *name, uint32_t val);
  void (*set_constant_i64)(component_module_t *mod, const char *name, int64_t val);
  void (*set_constant_u64)(component_module_t *mod, const char *name, uint64_t val);
  void (*set_constant_f64)(component_module_t *mod, const char *name, double val);
  void (*set_constant_string)(component_module_t *mod, const char *name, const char *val);

  /* --- v1: arguments --- */
  int (*args_length)(component_args_t *args);
  bool (*arg_bool)(component_args_t *args, int index);
  int32_t (*arg_i32)(component_args_t *args, int index);
  uint32_t (*arg_u32)(component_args_t *args, int index);
  int64_t (*arg_i64)(component_args_t *args, int index);
  uint64_t (*arg_u64)(component_args_t *args, int index);
  double (*arg_f64)(component_args_t *args, int index);
  void *(*arg_pointer)(component_args_t *args, int index);
  const char *(*arg_string)(component_args_t *args, int index, size_t *out_len);
  uint8_t *(*arg_buffer)(component_args_t *args, int index, size_t *out_len);

  /* --- v1: returns --- */
  void (*return_void)(component_args_t *args);
  void (*return_bool)(component_args_t *args, bool val);
  void (*return_i32)(component_args_t *args, int32_t val);
  void (*return_u32)(component_args_t *args, uint32_t val);
  void (*return_i64)(component_args_t *args, int64_t val);
  void (*return_u64)(component_args_t *args, uint64_t val);
  void (*return_f64)(component_args_t *args, double val);
  void (*return_pointer)(component_args_t *args, void *ptr);
  void (*return_string)(component_args_t *args, const char *str, size_t len);
  void (*return_buffer)(component_args_t *args, void *ptr, size_t len);

  /* --- v1: buffers and errors --- */
  void *(*create_buffer)(component_env_t *env, void *data, size_t length,
                         void (*free_fn)(void *data, void *hint), void *hint);
  bool (*get_buffer_info)(component_args_t *args, int index, component_buffer_info_t *out_info);
  void (*throw_error)(component_args_t *args, const char *message);

  /* --- v1: asynchronous work --- */
  component_async_work_t *(*create_async_work)(
      component_env_t *env, const char *name,
      component_async_execute_fn execute, component_async_complete_fn complete,
      void *data);
  void (*queue_async_work)(component_async_work_t *work);
  void (*cancel_async_work)(component_async_work_t *work);
  void (*delete_async_work)(component_async_work_t *work);

  /* --- v1: reference table registration (in-memory linker / snapshots) --- */
  void (*register_external_reference)(intptr_t ref);

  /* --- v2: capability dispatch --- */
  component_cap_ref_t (*arg_cap)(component_args_t *args, int index);
  void (*return_cap)(component_args_t *args, component_cap_ref_t ref);
  const component_cap_table_t *(*get_cap_table)(component_env_t *env);
} component_api_t;

/* Component entry point: receives env, its export namespace and the host table. */
typedef int (*component_module_init_fn)(component_env_t *env,
                                        component_module_t *exports,
                                        const component_api_t *api);

#define COMPONENT_MODULE_MAGIC 0x4C4F4142 /* 'LOAB' */

/* The only thing a component exports (via `_register_<name>`). */
typedef struct component_module_descriptor {
  uint32_t magic;   /* COMPONENT_MODULE_MAGIC */
  uint32_t version; /* COMPONENT_API_VERSION the component was built against */
  component_module_init_fn init_fn;
} component_module_descriptor_t;

#define COMPONENT_MODULE(name, init_fn)                                        \
  static component_module_descriptor_t _comp_desc_##name = {                   \
      COMPONENT_MODULE_MAGIC, COMPONENT_API_VERSION, init_fn};                 \
  COMPONENT_EXTERN_C COMPONENT_EXPORT void *_register_##name(void) {           \
    return (void *)&_comp_desc_##name;                                         \
  }

/* Backward-compatible registration aliases (lo / v8 era). */
#ifndef LO_MODULE
#define LO_MODULE(name, init_fn) COMPONENT_MODULE(name, init_fn)
#endif
#ifndef V8_MODULE
#define V8_MODULE(name, init_fn) COMPONENT_MODULE(name, init_fn)
#endif

/* WebAssembly guest exports (implemented by b8g-wasm-shim.c). */
COMPONENT_EXPORT const component_api_t *b8g_wasm_get_api(void);
COMPONENT_EXPORT void *b8g_wasm_alloc(size_t size);
COMPONENT_EXPORT void b8g_wasm_free(void *ptr);

/* Clean-name aliases for new code. Same types, no layout change. */
typedef component_type_t b8g_type_t;
typedef component_env_t b8g_env_t;
typedef component_module_t b8g_module_t;
typedef component_args_t b8g_args_t;
typedef component_api_t b8g_api_t;
typedef component_fast_call_def_t b8g_fast_call_def_t;
typedef component_fast_prop_def_t b8g_fast_prop_def_t;
typedef component_buffer_info_t b8g_buffer_info_t;
typedef component_cap_ref_t b8g_cap_ref_t;
typedef component_cap_table_t b8g_cap_table_t;
typedef component_module_descriptor_t b8g_module_descriptor_t;
typedef component_module_init_fn b8g_module_init_fn;

/* ========================================================================== */
/* 2. Versioned vtables: B8gAbiHeader                                         */
/* ========================================================================== */

/* "B8G3" header magic for append-only native vtables. Distinct from the
 * B8G_ARENA_V1 RAM-structure magic (0x33564742) that the kernel UAPI exposes
 * as B8G_ABI_MAGIC_V3, so the legacy macro name is intentionally not defined
 * here. */
#define B8G_VTABLE_MAGIC_V3 0x42384733u
#define B8G_VTABLE_HEADER_SIZE 32u

/* Every native B8G vtable starts with this header at offset 0, then appends
 * function slots per version. A vN provider serves every consumer with
 * min_version <= N. */
typedef struct B8gAbiHeader {
  uint32_t magic;       /* B8G_VTABLE_MAGIC_V3                                */
  uint32_t abi_version; /* monotonic append-only version: 3, 4, ..., N        */
  uint32_t struct_size; /* sizeof(concrete vtable) in bytes                   */
  uint32_t flags;       /* feature / relocation capability bits               */
  uint64_t schema_hash; /* fingerprint of the *data layouts* the slots use    */
  uint64_t build_id_lo; /* low 64 bits of the deterministic SHA-256 build id  */
} B8gAbiHeader;

typedef B8gAbiHeader b8g_vtable_header_t;

static inline void b8g_vtable_header_init(B8gAbiHeader *h, uint32_t abi_version,
                                          uint32_t struct_size, uint32_t flags,
                                          uint64_t schema_hash, uint64_t build_id_lo) {
  h->magic = B8G_VTABLE_MAGIC_V3;
  h->abi_version = abi_version;
  h->struct_size = struct_size;
  h->flags = flags;
  h->schema_hash = schema_hash;
  h->build_id_lo = build_id_lo;
}

/* Negotiation:
 *   1. magic must match
 *   2. abi_version >= min_version              (vN serves older consumers)
 *   3. struct_size >= required_size            (all needed slots present)
 *   4. schema_hash == expected (0 = don't care) (data-layout fence)
 * Returns 1 if the provider may be used, 0 otherwise. */
static inline int b8g_vtable_is_compatible(const B8gAbiHeader *provider,
                                           uint32_t min_version,
                                           uint32_t required_size,
                                           uint64_t expected_schema_hash) {
  if (provider == NULL) return 0;
  if (provider->magic != B8G_VTABLE_MAGIC_V3) return 0;
  if (provider->abi_version < min_version) return 0;
  if (provider->struct_size < required_size) return 0;
  if (provider->struct_size < B8G_VTABLE_HEADER_SIZE) return 0;
  if (expected_schema_hash != 0 && provider->schema_hash != expected_schema_hash) return 0;
  return 1;
}

/* Never read a slot beyond what the provider declared. Usage:
 *   if (B8G_VTABLE_HAS_SLOT(&vt->header, MyVTableV4, present_hdr)) ... */
#define B8G_VTABLE_HAS_SLOT(hdr_ptr, VTableType, field)                        \
  ((hdr_ptr) != NULL &&                                                        \
   (size_t)(hdr_ptr)->struct_size >=                                           \
       offsetof(VTableType, field) + sizeof(((VTableType *)0)->field))

/* ========================================================================== */
/* 3. Compatibility probes                                                     */
/* ========================================================================== */

/* component_api_t carries no size field; its version gates the slot groups. */
static inline bool b8g_api_is_compatible(const component_api_t *api, uint32_t min_version) {
  return api != NULL && api->version >= min_version;
}

static inline bool b8g_api_has_caps(const component_api_t *api) {
  return api != NULL && api->version >= 2 && api->arg_cap != NULL &&
         api->return_cap != NULL && api->get_cap_table != NULL;
}

static inline bool b8g_module_descriptor_is_valid(const component_module_descriptor_t *d,
                                                  uint32_t host_api_version) {
  /* A component built against version V runs on any host providing >= V. */
  return d != NULL && d->magic == COMPONENT_MODULE_MAGIC && d->init_fn != NULL &&
         d->version >= 1 && d->version <= host_api_version;
}

/* ========================================================================== */
/* 4. Kernel dispatch ring, task arena & external guard                       */
/* ========================================================================== */

/* The kernel enforces nothing itself. It dispatches ring entries to
 * capability slots and asks an externally injected guard (capability lattice,
 * quaternion locking, back-propagated revocation chain) before every call.
 * Without a guard the kernel fails closed. */

/* B8G_ARENA_V1 RAM-structure magic ("BGV3"), shared with the Holo-Linux UAPI. */
#define B8G_ARENA_MAGIC_V3 0x33564742u
#define B8G_ARENA_VERSION 3u

#define B8G_TASK_STATE_UNUSED 0u
#define B8G_TASK_STATE_LIVE 1u

#if defined(__cplusplus)
#define B8G_ALIGNAS(n) alignas(n)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define B8G_ALIGNAS(n) _Alignas(n)
#elif defined(__GNUC__) || defined(__clang__)
#define B8G_ALIGNAS(n) __attribute__((aligned(n)))
#elif defined(_MSC_VER)
#define B8G_ALIGNAS(n) __declspec(align(n))
#else
#define B8G_ALIGNAS(n)
#endif

/* 64-byte, cache-line aligned per-task header. Offsets 0..23 match the
 * holo-microkernel-zig B8gTaskArena layout (magic, abi_version, task_id,
 * state, sq_head, sq_tail). */
typedef struct b8g_task_arena {
  B8G_ALIGNAS(64) uint32_t magic; /* B8G_ARENA_MAGIC_V3                        */
  uint32_t abi_version;           /* B8G_ARENA_VERSION                         */
  uint32_t task_id;
  uint32_t state;                 /* B8G_TASK_STATE_*                          */
  uint32_t sq_head;
  uint32_t sq_tail;
  uint32_t cq_head;
  uint32_t cq_tail;
  uint32_t consumers;
  uint32_t generation;
  uint64_t dispatched;
  uint64_t refused;
  uint64_t reserved;
} b8g_task_arena_t;

/* 64-byte ring entry, layout-identical to the Holo-Linux UAPI
 * `struct b8g_ring_entry` (B8G_ARENA_V1). `cap_handle` selects the slot in
 * the submitting task's capability table; `opcode` is the method selector. */
typedef struct b8g_ring_entry_t {
  uint16_t opcode;
  uint16_t flags;
  uint32_t cap_handle;
  uint64_t peer_id;
  uint64_t payload_off;
  uint32_t payload_len;
  uint32_t status; /* written by the kernel on completion (B8G_STATUS_*) */
  uint64_t seq_id;
  uint64_t deadline_ns;
  uint64_t tag[2];
} b8g_ring_entry_t;

/* Completion status written by the kernel. Handler-defined statuses should
 * be 0 (OK) or >= B8G_STATUS_USER. */
#define B8G_STATUS_OK 0u
#define B8G_STATUS_NO_CAP 1u  /* no live capability in that slot           */
#define B8G_STATUS_DENIED 2u  /* guard refused this call                    */
#define B8G_STATUS_REVOKED 3u /* guard reported the capability revoked      */
#define B8G_STATUS_USER 16u

/* Handler behind a capability slot. `task_arena` points at the submitting
 * task's 64-byte arena header. Returns the completion status. */
typedef uint32_t (*b8g_cap_handler_fn)(void *ctx, b8g_ring_entry_t *entry, void *task_arena);

/* Guard verdicts. */
#define B8G_GATE_ALLOW 0u
#define B8G_GATE_DENY 1u    /* not now; the capability stays             */
#define B8G_GATE_REVOKED 2u /* permanently invalid; kernel drops the slot */

#define B8G_GUARD_ABI_VERSION 3u

/* External guard, injected into the kernel. Versioned like every vtable. */
typedef struct b8g_guard_vtable {
  B8gAbiHeader header; /* abi_version >= B8G_GUARD_ABI_VERSION */
  void *ctx;
  /* Required: verdict for calling a capability bound to `lock` with `mask`. */
  uint32_t (*gate)(void *ctx, uint64_t lock, uint64_t required_mask);
  /* Optional: a task lost its last consumer and was unloaded. */
  void (*on_unloaded)(void *ctx, uint32_t task_id, uint32_t generation);
  /* Optional: roll the task's state back (e.g. by conjugation). The kernel
   * passes its arena and does not interpret the result. */
  int32_t (*rollback)(void *ctx, uint32_t task_id, void *task_arena, size_t arena_size);
} b8g_guard_vtable_t;

/* Declarative task manifest (versioned by B8gAbiHeader). Tooling emits one
 * static const b8g_task_spec_t instead of imperative spawn/grant glue; the
 * kernel materializes it atomically (all-or-nothing, zero partial state). */
#define B8G_TASK_SPEC_ABI_VERSION 3u

typedef struct b8g_cap_spec {
  uint32_t slot;          /* 0 = auto-assign, >=1 = pinned cap_handle slot */
  uint32_t flags;         /* reserved (must be 0)                          */
  b8g_cap_handler_fn handler;
  void *ctx;
  uint64_t lock;          /* opaque guard lock handle                      */
  uint64_t required_mask; /* constant-time guard capability bitmask        */
} b8g_cap_spec_t;

typedef struct b8g_task_spec {
  B8gAbiHeader header;    /* B8G_VTABLE_MAGIC_V3, abi_version >= 3         */
  const component_module_descriptor_t *descriptor; /* optional 'LOAB'      */
  const b8g_cap_spec_t *caps;
  uint32_t cap_count;
  uint32_t initial_consumers; /* 0 defaults to 1                           */
} b8g_task_spec_t;

#define B8G_TASK_SPEC_HEADER_INIT(schema_hash_val, build_id_val)               \
  { B8G_VTABLE_MAGIC_V3, B8G_TASK_SPEC_ABI_VERSION,                            \
    (uint32_t)sizeof(b8g_task_spec_t), 0u, (schema_hash_val), (build_id_val) }

/* Mode B (Default): Zero-copy batched ring helpers for WASM linear memory or
 * shared B8G_ARENA_V1 peers. `ring_mask` MUST be `(capacity - 1)` where
 * `capacity` is a power of two. The guest pushes 1..N entries and kicks the
 * kernel once. */
static inline bool b8g_ring_sq_push(b8g_task_arena_t *arena, b8g_ring_entry_t *sq,
                                    uint32_t ring_mask, const b8g_ring_entry_t *entry) {
  uint32_t cap;
  if (arena == NULL || sq == NULL || entry == NULL) return false;
  cap = ring_mask + 1u;
  if ((uint32_t)(arena->sq_tail - arena->sq_head) >= cap) return false;
  sq[arena->sq_tail & ring_mask] = *entry;
  arena->sq_tail += 1u;
  return true;
}

static inline bool b8g_ring_cq_pop(b8g_task_arena_t *arena, const b8g_ring_entry_t *cq,
                                   uint32_t ring_mask, b8g_ring_entry_t *out) {
  if (arena == NULL || cq == NULL || out == NULL) return false;
  if (arena->cq_tail == arena->cq_head) return false;
  *out = cq[arena->cq_head & ring_mask];
  arena->cq_head += 1u;
  return true;
}

#if defined(__wasm__)
/* Single Mode B host import for freestanding WASM guests: notifies the kernel
 * to drain up to `max_ops` queued SQ entries from the guest's shared ring. */
__attribute__((import_module("b8g"), import_name("kick")))
extern uint32_t b8g_kick(uint32_t max_ops);
#endif

/* ========================================================================== */
/* Layout freeze (holo-abi-golden.v1, 64-bit targets)                         */
/* ========================================================================== */

#if defined(__cplusplus)
#define B8G_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#define B8G_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#else
#define B8G_STATIC_ASSERT(cond, msg)
#endif

B8G_STATIC_ASSERT(sizeof(B8gAbiHeader) == 32, "B8gAbiHeader must be 32 bytes");
B8G_STATIC_ASSERT(offsetof(B8gAbiHeader, abi_version) == 4, "B8gAbiHeader.abi_version");
B8G_STATIC_ASSERT(offsetof(B8gAbiHeader, struct_size) == 8, "B8gAbiHeader.struct_size");
B8G_STATIC_ASSERT(offsetof(B8gAbiHeader, flags) == 12, "B8gAbiHeader.flags");
B8G_STATIC_ASSERT(offsetof(B8gAbiHeader, schema_hash) == 16, "B8gAbiHeader.schema_hash");
B8G_STATIC_ASSERT(offsetof(B8gAbiHeader, build_id_lo) == 24, "B8gAbiHeader.build_id_lo");
B8G_STATIC_ASSERT(sizeof(component_cap_ref_t) == 24, "component_cap_ref_t");
B8G_STATIC_ASSERT(offsetof(component_cap_ref_t, interface_id) == 16, "cap_ref.interface_id");
B8G_STATIC_ASSERT(offsetof(component_cap_ref_t, flags) == 20, "cap_ref.flags");
B8G_STATIC_ASSERT(sizeof(b8g_task_arena_t) == 64, "b8g_task_arena_t must be 64 bytes");
B8G_STATIC_ASSERT(offsetof(b8g_task_arena_t, sq_tail) == 20, "task_arena.sq_tail");
B8G_STATIC_ASSERT(offsetof(b8g_task_arena_t, consumers) == 32, "task_arena.consumers");
B8G_STATIC_ASSERT(sizeof(b8g_ring_entry_t) == 64, "b8g_ring_entry_t must be 64 bytes");
B8G_STATIC_ASSERT(offsetof(b8g_ring_entry_t, payload_off) == 16, "ring.payload_off");
B8G_STATIC_ASSERT(offsetof(b8g_ring_entry_t, status) == 28, "ring.status");
B8G_STATIC_ASSERT(offsetof(b8g_ring_entry_t, tag) == 48, "ring.tag");
B8G_STATIC_ASSERT(offsetof(b8g_guard_vtable_t, header) == 0, "guard vtable starts with B8gAbiHeader");
B8G_STATIC_ASSERT(offsetof(b8g_task_spec_t, header) == 0, "task spec starts with B8gAbiHeader");

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
B8G_STATIC_ASSERT(sizeof(component_fast_string_t) == 16, "component_fast_string_t");
B8G_STATIC_ASSERT(sizeof(component_fast_call_def_t) == 48, "component_fast_call_def_t");
B8G_STATIC_ASSERT(offsetof(component_fast_call_def_t, return_type) == 24, "fast_call.return_type");
B8G_STATIC_ASSERT(offsetof(component_fast_call_def_t, param_count) == 28, "fast_call.param_count");
B8G_STATIC_ASSERT(offsetof(component_fast_call_def_t, param_types) == 32, "fast_call.param_types");
B8G_STATIC_ASSERT(offsetof(component_fast_call_def_t, has_receiver) == 40, "fast_call.has_receiver");
B8G_STATIC_ASSERT(sizeof(component_fast_prop_def_t) == 48, "component_fast_prop_def_t");
B8G_STATIC_ASSERT(offsetof(component_fast_prop_def_t, prop_type) == 40, "fast_prop.prop_type");
B8G_STATIC_ASSERT(sizeof(component_buffer_info_t) == 16, "component_buffer_info_t");
B8G_STATIC_ASSERT(sizeof(component_cap_table_t) == 24, "component_cap_table_t");
B8G_STATIC_ASSERT(sizeof(component_module_descriptor_t) == 16, "component_module_descriptor_t");
B8G_STATIC_ASSERT(offsetof(component_module_descriptor_t, init_fn) == 8, "descriptor.init_fn");
/* 1 version word (padded to 8) + 40 v1 slots + 3 v2 slots. */
B8G_STATIC_ASSERT(sizeof(component_api_t) == 8 + 43 * sizeof(void *), "component_api_t slot count");
B8G_STATIC_ASSERT(offsetof(component_api_t, register_external_reference) == 8 + 39 * sizeof(void *),
                  "component_api_t.register_external_reference");
B8G_STATIC_ASSERT(offsetof(component_api_t, arg_cap) == 8 + 40 * sizeof(void *),
                  "component_api_t v2 slots must follow v1");
#endif

#ifdef __cplusplus
}
#endif

#endif /* AWESOME_OS_COMPONENT_BINDING_H */
#endif /* B8G_KERNEL_ABI_H */
