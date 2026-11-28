/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g_lo.h - C11 host bridge for just-js/lo/lib/b8g.
 *
 * Loads native B8G COMPONENT_MODULE shared libraries via platform-dl.h,
 * validates the 'LOAB' descriptor against b8g-abi.h, and exposes a minimal
 * handle-based dispatch surface for lo's V8 fast-call binding generator.
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int32_t b8g_lo_load_module(const char *path, const char *mod_name);
int32_t b8g_lo_method_count(int32_t handle);
double b8g_lo_call_f64(int32_t handle, const char *method, double a0, double a1, double a2);
double b8g_lo_call_str_f64(int32_t handle, const char *method, const char *s0, const char *s1,
                           double a0, double a1, double a2);
void b8g_lo_unload_module(int32_t handle);

#ifdef __cplusplus
}
#endif
