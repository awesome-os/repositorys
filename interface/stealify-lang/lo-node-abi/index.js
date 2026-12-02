// SPDX-License-Identifier: BSD-3-Clause

function resolveBinding(injectedBinding) {
  if (injectedBinding && typeof injectedBinding === 'object') {
    return injectedBinding
  }
  const loRuntime = globalThis.lo
  if (!loRuntime || typeof loRuntime.load !== 'function') {
    throw new Error(
      "node-abi binding unavailable: pass a binding object or run inside just-js/lo (lo.load('node-abi'))"
    )
  }
  const loaded = loRuntime.load('node-abi')
  if (!loaded || typeof loaded !== 'object') {
    throw new Error("lo.load('node-abi') did not return a binding object")
  }
  return loaded['node-abi'] ?? loaded.node_abi ?? loaded
}

function loadModule(path, injectedBinding) {
  if (typeof path !== 'string' || path.length === 0) {
    throw new TypeError('loadModule(path) requires a non-empty string path')
  }
  const binding = resolveBinding(injectedBinding)
  const handle = binding.loadModule(path)
  if (typeof handle !== 'number' || handle < 1) {
    throw new Error(`Failed to load Node-API module: ${path}`)
  }

  let unloaded = false
  return {
    handle,
    path,
    exportCount() {
      return unloaded ? -1 : binding.exportCount(handle)
    },
    callF64(fnName, a0 = 0, a1 = 0) {
      if (unloaded) {
        throw new Error(`Node-API module already unloaded: ${path}`)
      }
      return binding.callF64(handle, fnName, a0, a1)
    },
    hasSymbol(symName) {
      if (unloaded) {
        return false
      }
      return binding.hasSymbol(handle, symName) === 1
    },
    unload() {
      if (!unloaded) {
        unloaded = true
        binding.unloadModule(handle)
      }
    },
  }
}

export { loadModule }
export default { loadModule }
