function resolveBinding(binding) {
  if (binding) return binding
  if (typeof globalThis.lo?.load === 'function') {
    const loaded = globalThis.lo.load('b8g')
    return loaded?.b8g ?? loaded
  }
  throw new Error('b8g native binding unavailable: run inside just-js/lo or pass a binding object')
}

export function loadModule(path, modName, binding) {
  const native = resolveBinding(binding)
  const handle = native.loadModule(path, modName)
  if (handle < 1) {
    throw new Error(`b8g: failed to load module '${modName}' from '${path}'`)
  }

  let unloaded = false

  const ensureLoaded = () => {
    if (unloaded) {
      throw new Error(`b8g: module '${modName}' (handle ${handle}) has been unloaded`)
    }
  }

  return {
    handle,
    name: modName,
    path,
    methodCount() {
      ensureLoaded()
      return native.methodCount(handle)
    },
    call(method, ...args) {
      ensureLoaded()
      if (typeof args[0] === 'string') {
        const s0 = args[0]
        const s1 = typeof args[1] === 'string' ? args[1] : ''
        const a0 = Number(args[2] ?? 0)
        const a1 = Number(args[3] ?? 0)
        const a2 = Number(args[4] ?? 0)
        return native.callStrF64(handle, method, s0, s1, a0, a1, a2)
      }
      const a0 = Number(args[0] ?? 0)
      const a1 = Number(args[1] ?? 0)
      const a2 = Number(args[2] ?? 0)
      return native.callF64(handle, method, a0, a1, a2)
    },
    callF64(method, a0 = 0, a1 = 0, a2 = 0) {
      ensureLoaded()
      return native.callF64(handle, method, a0, a1, a2)
    },
    callStrF64(method, s0 = '', s1 = '', a0 = 0, a1 = 0, a2 = 0) {
      ensureLoaded()
      return native.callStrF64(handle, method, s0, s1, a0, a1, a2)
    },
    unload() {
      if (unloaded) return
      unloaded = true
      native.unloadModule(handle)
    }
  }
}

export default { loadModule }
