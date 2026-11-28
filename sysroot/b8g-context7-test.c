/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-context7-test.c - End-to-end test of the 7-Tuple Context Gate ->
 * b8g_guard_vtable_t -> atomic b8g_kernel_materialize() -> Mode B B8G-SI ring.
 */
#include <assert.h>
#include <stdio.h>

#include "b8g-kernel.h"
#include "b8g-c.h"
#include "b8g-context7.h"

static uint32_t noop_stream_handler(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)ctx;
  (void)arena;
  e->tag[0] = e->payload_len;
  return B8G_STATUS_OK;
}

static void test_admissibility_invariants(void) {
  b8g_context7_t caller = {
      .boundary = B8G_BOUNDARY_HOST_WIN32,
      .display = B8G_DISPLAY_HEADLESS,
      .lifetime = B8G_LIFETIME_EPHEMERAL,
      .transport = B8G_TRANSPORT_ARENA,
      .locality = B8G_LOCALITY_LOCAL_RAM,
      .persona = B8G_PERSONA_CONSUMER,
      .flags = B8G_CTX_FLAG_PRIVATE_DATA,
      .cap_mask = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE,
      .epoch = 5u,
      .tenant_id = 42u,
  };

  /* Admissible headless consumer request */
  b8g_context7_t ok_req = {
      .boundary = B8G_BOUNDARY_WASI,
      .display = B8G_DISPLAY_HEADLESS,
      .lifetime = B8G_LIFETIME_ONESHOT,
      .transport = B8G_TRANSPORT_ARENA,
      .locality = B8G_LOCALITY_LOCAL_RAM,
      .persona = B8G_PERSONA_CONSUMER,
      .flags = 0u,
      .cap_mask = B8G_SI_CAP_CAS_READ | B8G_SI_CAP_STREAM_PUSH,
      .epoch = 3u,
      .tenant_id = 42u,
  };
  assert(b8g_context7_check_admissibility(&caller, &ok_req) == B8G_CTX_OK);
  assert(!b8g_context7_attach_devops(&caller));

  /* Violate all 6 axes at once and verify fail-closed bitmask */
  b8g_context7_t bad_req = {
      .boundary = B8G_BOUNDARY_REMOTE,
      .display = B8G_DISPLAY_INTERACTIVE,      /* D violation */
      .lifetime = B8G_LIFETIME_DAEMON,
      .transport = B8G_TRANSPORT_HTTP_LOCAL,   /* T / B8G016 violation */
      .locality = B8G_LOCALITY_PUBLIC_EDGE,    /* Lambda private-data violation */
      .persona = B8G_PERSONA_DEVOPS,           /* Omega escalation */
      .flags = B8G_CTX_FLAG_PRIVATE_DATA,
      .cap_mask = B8G_SI_CAP_ENTROPY,          /* kappa missing cap */
      .epoch = 9u,                             /* kappa stale epoch */
      .tenant_id = 99u,                        /* kappa tenant mismatch */
  };
  uint32_t v = b8g_context7_check_admissibility(&caller, &bad_req);
  assert((v & B8G_CTX_ERR_DISPLAY) != 0u);
  assert((v & B8G_CTX_ERR_HTTP_IPC) != 0u);
  assert((v & B8G_CTX_ERR_CAPABILITY) != 0u);
  assert((v & B8G_CTX_ERR_EPOCH_STALE) != 0u);
  assert((v & B8G_CTX_ERR_LOCALITY) != 0u);
  assert((v & B8G_CTX_ERR_PERSONA) != 0u);
  assert((v & B8G_CTX_ERR_TENANT) != 0u);
}

static void test_e2e_meet_materialize_and_revoke(void) {
  b8g_context7_t caller = {
      .boundary = B8G_BOUNDARY_HOST_WIN32,
      .display = B8G_DISPLAY_INTERACTIVE,
      .lifetime = B8G_LIFETIME_WARM_RAM,
      .transport = B8G_TRANSPORT_ARENA,
      .locality = B8G_LOCALITY_LOCAL_RAM,
      .persona = B8G_PERSONA_DEVOPS,
      .flags = 0u,
      .cap_mask = B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_TIME | B8G_SI_CAP_RELEASE,
      .epoch = 10u,
      .tenant_id = 7u,
  };
  b8g_context7_t req = {
      .boundary = B8G_BOUNDARY_WASI,
      .display = B8G_DISPLAY_HEADLESS,
      .lifetime = B8G_LIFETIME_ONESHOT,
      .transport = B8G_TRANSPORT_ARENA,
      .locality = B8G_LOCALITY_LOCAL_RAM,
      .persona = B8G_PERSONA_CONSUMER,
      .flags = 0u,
      .cap_mask = B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE,
      .epoch = 10u,
      .tenant_id = 7u,
  };
  assert(b8g_context7_check_admissibility(&caller, &req) == B8G_CTX_OK);

  /* Monotonic meet narrows capabilities and persona */
  b8g_context7_t eff = b8g_context7_meet(&caller, &req);
  assert(eff.cap_mask == (B8G_SI_CAP_STREAM_PUSH | B8G_SI_CAP_RELEASE));
  assert(eff.persona == B8G_PERSONA_CONSUMER);
  assert(!b8g_context7_attach_devops(&eff)); /* consumer gets zero telemetry overhead */
  assert(b8g_context7_attach_devops(&caller));

  /* Wire C_eff into b8g_guard_vtable_t and materialize declaratively */
  b8g_context7_guard_t gstate = { .effective = eff, .revoked_lock = 0u, .unloaded_count = 0u };
  b8g_guard_vtable_t gvt = b8g_context7_make_guard(&gstate);

  b8g_kernel_t k;
  assert(b8g_kernel_init(&k, &gvt) == B8G_OK);

  static const b8g_cap_spec_t kCaps[2] = {
      { 1u, 0u, noop_stream_handler, NULL, 0x101u, B8G_SI_CAP_STREAM_PUSH },
      { 2u, 0u, noop_stream_handler, NULL, 0x102u, B8G_SI_CAP_TIME }, /* narrowed out! */
  };
  static const b8g_task_spec_t kSpec = {
      B8G_TASK_SPEC_HEADER_INIT(0u, 0u), NULL, kCaps, 2u, 1u,
  };

  uint32_t task = 0u;
  assert(b8g_kernel_materialize(&k, &kSpec, NULL, 0u, &task) == B8G_OK);

  /* Slot 1 (STREAM_PUSH) allowed; slot 2 (TIME, narrowed out by meet) denied! */
  b8g_ring_entry_t e1 = { .opcode = B8G_SI_OP_STREAM_PUSH, .cap_handle = 1u, .payload_len = 12u };
  b8g_ring_entry_t e2 = { .opcode = B8G_SI_OP_TIME_NOW, .cap_handle = 2u };
  b8g_ring_entry_t r = {0};
  assert(b8g_kernel_submit(&k, task, &e1) == B8G_OK);
  assert(b8g_kernel_submit(&k, task, &e2) == B8G_OK);
  assert(b8g_kernel_run(&k, 4u) == 2u);
  assert(b8g_kernel_pop_completion(&k, task, &r) && r.status == B8G_STATUS_OK && r.tag[0] == 12u);
  assert(b8g_kernel_pop_completion(&k, task, &r) && r.status == B8G_STATUS_DENIED);

  /* Live revocation + zero-zombie release */
  gstate.revoked_lock = 0x101u;
  assert(b8g_kernel_submit(&k, task, &e1) == B8G_OK);
  b8g_kernel_run(&k, 2u);
  assert(b8g_kernel_pop_completion(&k, task, &r) && r.status == B8G_STATUS_REVOKED);
  assert(b8g_kernel_release(&k, task) == B8G_OK);
  assert(gstate.unloaded_count == 1u && b8g_kernel_arena(&k, task) == NULL);
}

int main(void) {
  test_admissibility_invariants();
  test_e2e_meet_materialize_and_revoke();
  puts("b8g-context7-test: 7-tuple admissibility, meet, materialize & revoke passed.");
  return 0;
}
