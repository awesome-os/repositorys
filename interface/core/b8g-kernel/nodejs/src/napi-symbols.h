/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * napi-symbols.h - Zero-dependency Node-API (N-API v8) dynamic binding table.
 *
 * Resolves all `napi_*` symbols directly from the running `node` host process
 * at addon load time — zero `node-gyp`, zero `node_api.h`, zero `node.lib`.
 */
#ifndef B8G_NODEJS_SRC_NAPI_SYMBOLS_H
#define B8G_NODEJS_SRC_NAPI_SYMBOLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "platform-dl.h"

typedef struct napi_env__ *napi_env;
typedef struct napi_value__ *napi_value;
typedef struct napi_callback_info__ *napi_callback_info;

typedef enum { napi_ok = 0 } napi_status;

typedef enum {
  napi_undefined = 0,
  napi_null = 1,
  napi_boolean = 2,
  napi_number = 3,
  napi_string = 4,
  napi_symbol = 5,
  napi_object = 6,
  napi_function = 7,
  napi_external = 8,
  napi_bigint = 9
} napi_valuetype;

#define NAPI_AUTO_LENGTH ((size_t)-1)

typedef napi_value (*napi_callback)(napi_env env, napi_callback_info info);

typedef struct {
  napi_status (*get_undefined)(napi_env, napi_value *);
  napi_status (*typeof_val)(napi_env, napi_value, napi_valuetype *);
  napi_status (*create_object)(napi_env, napi_value *);
  napi_status (*create_function)(napi_env, const char *, size_t, napi_callback,
                                 void *, napi_value *);
  napi_status (*set_named_property)(napi_env, napi_value, const char *,
                                    napi_value);
  napi_status (*get_cb_info)(napi_env, napi_callback_info, size_t *,
                             napi_value *, napi_value *, void **);
  napi_status (*get_boolean)(napi_env, bool, napi_value *);
  napi_status (*create_int32)(napi_env, int32_t, napi_value *);
  napi_status (*create_uint32)(napi_env, uint32_t, napi_value *);
  napi_status (*create_int64)(napi_env, int64_t, napi_value *);
  napi_status (*create_double)(napi_env, double, napi_value *);
  napi_status (*create_bigint_uint64)(napi_env, uint64_t, napi_value *);
  napi_status (*create_string_utf8)(napi_env, const char *, size_t,
                                    napi_value *);
  napi_status (*create_buffer_copy)(napi_env, size_t, const void *, void **,
                                    napi_value *);
  napi_status (*get_value_bool)(napi_env, napi_value, bool *);
  napi_status (*get_value_int32)(napi_env, napi_value, int32_t *);
  napi_status (*get_value_uint32)(napi_env, napi_value, uint32_t *);
  napi_status (*get_value_int64)(napi_env, napi_value, int64_t *);
  napi_status (*get_value_double)(napi_env, napi_value, double *);
  napi_status (*get_value_bigint_uint64)(napi_env, napi_value, uint64_t *,
                                         bool *);
  napi_status (*get_value_bigint_int64)(napi_env, napi_value, int64_t *,
                                        bool *);
  napi_status (*get_value_string_utf8)(napi_env, napi_value, char *, size_t,
                                       size_t *);
  napi_status (*get_buffer_info)(napi_env, napi_value, void **, size_t *);
  napi_status (*throw_error)(napi_env, const char *, const char *);
} b8g_napi_t;

static b8g_napi_t g_napi;

#define B8G_LOAD_NAPI(field, sym_name)                                         \
  do {                                                                         \
    void *raw_fn_ = NULL;                                                      \
    {                                                                          \
      __typeof__(b8g_host_sym(sym_name)) p_ = b8g_host_sym(sym_name);          \
      if (!p_) return false;                                                   \
      memcpy(&raw_fn_, &p_, sizeof(raw_fn_));                                  \
    }                                                                          \
    memcpy(&g_napi.field, &raw_fn_, sizeof(g_napi.field));                     \
  } while (0)

static bool b8g_napi_load_symbols(void) {
  if (g_napi.create_object != NULL) return true;
  B8G_LOAD_NAPI(get_undefined, "napi_get_undefined");
  B8G_LOAD_NAPI(typeof_val, "napi_typeof");
  B8G_LOAD_NAPI(create_object, "napi_create_object");
  B8G_LOAD_NAPI(create_function, "napi_create_function");
  B8G_LOAD_NAPI(set_named_property, "napi_set_named_property");
  B8G_LOAD_NAPI(get_cb_info, "napi_get_cb_info");
  B8G_LOAD_NAPI(get_boolean, "napi_get_boolean");
  B8G_LOAD_NAPI(create_int32, "napi_create_int32");
  B8G_LOAD_NAPI(create_uint32, "napi_create_uint32");
  B8G_LOAD_NAPI(create_int64, "napi_create_int64");
  B8G_LOAD_NAPI(create_double, "napi_create_double");
  B8G_LOAD_NAPI(create_bigint_uint64, "napi_create_bigint_uint64");
  B8G_LOAD_NAPI(create_string_utf8, "napi_create_string_utf8");
  B8G_LOAD_NAPI(create_buffer_copy, "napi_create_buffer_copy");
  B8G_LOAD_NAPI(get_value_bool, "napi_get_value_bool");
  B8G_LOAD_NAPI(get_value_int32, "napi_get_value_int32");
  B8G_LOAD_NAPI(get_value_uint32, "napi_get_value_uint32");
  B8G_LOAD_NAPI(get_value_int64, "napi_get_value_int64");
  B8G_LOAD_NAPI(get_value_double, "napi_get_value_double");
  B8G_LOAD_NAPI(get_value_bigint_uint64, "napi_get_value_bigint_uint64");
  B8G_LOAD_NAPI(get_value_bigint_int64, "napi_get_value_bigint_int64");
  B8G_LOAD_NAPI(get_value_string_utf8, "napi_get_value_string_utf8");
  B8G_LOAD_NAPI(get_buffer_info, "napi_get_buffer_info");
  B8G_LOAD_NAPI(throw_error, "napi_throw_error");
  return true;
}

#endif /* B8G_NODEJS_SRC_NAPI_SYMBOLS_H */
