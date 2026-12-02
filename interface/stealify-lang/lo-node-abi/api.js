// SPDX-License-Identifier: BSD-3-Clause
const api = {
  loadModule: {
    parameters: ['string'],
    result: 'i32',
    name: 'b8g_node_abi_load_module',
  },
  exportCount: {
    parameters: ['i32'],
    result: 'i32',
    name: 'b8g_node_abi_export_count',
  },
  callF64: {
    parameters: ['i32', 'string', 'f64', 'f64'],
    result: 'f64',
    name: 'b8g_node_abi_call_f64',
  },
  hasSymbol: {
    parameters: ['i32', 'string'],
    result: 'i32',
    name: 'b8g_node_abi_has_symbol',
  },
  unloadModule: {
    parameters: ['i32'],
    result: 'void',
    name: 'b8g_node_abi_unload_module',
  },
}

const name = 'node-abi'
const includes = ['node_abi_lo.h']
const externs = ['node_abi_lo.h']
const obj = ['node_abi_lo.o']

export { api, name, includes, obj, externs }
