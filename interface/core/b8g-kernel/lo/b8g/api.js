const api = {
  loadModule: {
    parameters: ['string', 'string'],
    pointers: ['const char*', 'const char*'],
    result: 'i32',
    name: 'b8g_lo_load_module'
  },
  methodCount: {
    parameters: ['i32'],
    result: 'i32',
    name: 'b8g_lo_method_count'
  },
  callF64: {
    parameters: ['i32', 'string', 'f64', 'f64', 'f64'],
    pointers: [undefined, 'const char*'],
    result: 'f64',
    name: 'b8g_lo_call_f64'
  },
  callStrF64: {
    parameters: ['i32', 'string', 'string', 'string', 'f64', 'f64', 'f64'],
    pointers: [undefined, 'const char*', 'const char*', 'const char*'],
    result: 'f64',
    name: 'b8g_lo_call_str_f64'
  },
  unloadModule: {
    parameters: ['i32'],
    result: 'void',
    name: 'b8g_lo_unload_module'
  }
}

const name = 'b8g'
const includes = ['b8g_lo.h']
const externs = ['b8g_lo.h']
const obj = ['b8g_lo.o']

export { api, name, includes, obj, externs }
