/* SPDX-License-Identifier: BSD-3-Clause */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int32_t b8g_node_abi_load_module(const char *path);
int32_t b8g_node_abi_export_count(int32_t handle);
double b8g_node_abi_call_f64(int32_t handle, const char *fn_name, double a0,
                             double a1);
int32_t b8g_node_abi_has_symbol(int32_t handle, const char *sym_name);
void b8g_node_abi_unload_module(int32_t handle);

#ifdef __cplusplus
}
#endif
