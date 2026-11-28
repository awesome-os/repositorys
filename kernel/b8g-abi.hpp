/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-abi.hpp - Zero-overhead C++ wrapper over b8g-abi.h.
 *
 * Header-only, no exceptions, no RTTI, no allocation. Every call forwards to
 * the injected component_api_t table, so a component written against this
 * wrapper still links against nothing but the descriptor it exports.
 *
 * Source compatible with the previous b8g_abi.hpp (namespace `component`,
 * classes `Args` and `Module`); `b8g::` is an alias for new code.
 */
#pragma once

#include "b8g-abi.h"

namespace component {

class Args {
public:
  Args(component_args_t *args, const component_api_t *api) : args_(args), api_(api) {}

  int length() const { return api_->args_length(args_); }

  bool bool_val(int idx) const { return api_->arg_bool(args_, idx); }
  int32_t i32(int idx) const { return api_->arg_i32(args_, idx); }
  uint32_t u32(int idx) const { return api_->arg_u32(args_, idx); }
  int64_t i64(int idx) const { return api_->arg_i64(args_, idx); }
  uint64_t u64(int idx) const { return api_->arg_u64(args_, idx); }
  double f64(int idx) const { return api_->arg_f64(args_, idx); }
  void *pointer(int idx) const { return api_->arg_pointer(args_, idx); }
  const char *string(int idx, size_t *len = nullptr) const {
    return api_->arg_string(args_, idx, len);
  }
  uint8_t *buffer(int idx, size_t *len = nullptr) const {
    return api_->arg_buffer(args_, idx, len);
  }
  bool buffer_info(int idx, component_buffer_info_t *out) const {
    return api_->get_buffer_info(args_, idx, out);
  }

  /* v2: returns a null reference on hosts without capability slots. */
  component_cap_ref_t capability(int idx) const {
    if (b8g_api_has_caps(api_)) return api_->arg_cap(args_, idx);
    component_cap_ref_t empty = {0, 0, 0, 0};
    return empty;
  }

  void result() { api_->return_void(args_); }
  void result(bool v) { api_->return_bool(args_, v); }
  void result(int32_t v) { api_->return_i32(args_, v); }
  void result(uint32_t v) { api_->return_u32(args_, v); }
  void result(int64_t v) { api_->return_i64(args_, v); }
  void result(uint64_t v) { api_->return_u64(args_, v); }
  void result(double v) { api_->return_f64(args_, v); }
  void result(void *v) { api_->return_pointer(args_, v); }
  void result(const char *s, size_t len) { api_->return_string(args_, s, len); }
  void result_buffer(void *ptr, size_t len) { api_->return_buffer(args_, ptr, len); }

  /* v2: returns false (and does nothing) on hosts without capability slots. */
  bool result_capability(component_cap_ref_t cap) {
    if (!b8g_api_has_caps(api_)) return false;
    api_->return_cap(args_, cap);
    return true;
  }

  void error(const char *msg) { api_->throw_error(args_, msg); }

  component_args_t *raw() const { return args_; }
  const component_api_t *api() const { return api_; }

private:
  component_args_t *args_;
  const component_api_t *api_;
};

class Module {
public:
  Module(component_module_t *mod, const component_api_t *api) : mod_(mod), api_(api) {}

  void method(const char *name, component_callback_fn fn) { api_->set_method(mod_, name, fn); }
  void fast_method(const component_fast_call_def_t &def) { api_->set_fast_method(mod_, &def); }
  void prop(const char *name, component_getter_fn getter, component_setter_fn setter = nullptr) {
    api_->set_prop(mod_, name, getter, setter);
  }
  void fast_prop(const component_fast_prop_def_t &def) { api_->set_fast_prop(mod_, &def); }

  void constant(const char *name, int32_t val) { api_->set_constant_i32(mod_, name, val); }
  void constant(const char *name, uint32_t val) { api_->set_constant_u32(mod_, name, val); }
  void constant(const char *name, int64_t val) { api_->set_constant_i64(mod_, name, val); }
  void constant(const char *name, uint64_t val) { api_->set_constant_u64(mod_, name, val); }
  void constant(const char *name, double val) { api_->set_constant_f64(mod_, name, val); }
  void constant(const char *name, const char *val) { api_->set_constant_string(mod_, name, val); }

  void submodule(const char *name, component_module_t *submod) {
    api_->set_submodule(mod_, name, submod);
  }
  Module create_submodule(component_env_t *env, const char *name) {
    component_module_t *sub = api_->create_module(env, name);
    api_->set_submodule(mod_, name, sub);
    return Module(sub, api_);
  }

  component_module_t *raw() const { return mod_; }
  const component_api_t *api() const { return api_; }

private:
  component_module_t *mod_;
  const component_api_t *api_;
};

/* Typed view over a versioned vtable that starts with B8gAbiHeader. */
template <typename VTable>
class VTableRef {
public:
  explicit VTableRef(const VTable *vt) : vt_(vt) {}

  const B8gAbiHeader *header() const { return reinterpret_cast<const B8gAbiHeader *>(vt_); }

  bool compatible(uint32_t min_version, uint64_t expected_schema_hash = 0,
                  uint32_t required_size = static_cast<uint32_t>(sizeof(VTable))) const {
    return b8g_vtable_is_compatible(header(), min_version, required_size, expected_schema_hash) != 0;
  }

  const VTable *operator->() const { return vt_; }
  const VTable *get() const { return vt_; }

private:
  const VTable *vt_;
};

} // namespace component

namespace b8g = component;
