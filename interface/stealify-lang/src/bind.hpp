/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/bind.hpp - Zero-STL C++20 compile-time component function binder.
 *
 * Lets native functions register directly via `mod.fn<add>("add")`:
 *   - Automatically deduces `component_type_t` param & return tags at compile time.
 *   - Generates the `component_args_t` unpacking trampoline with zero boilerplate.
 *   - Feeds exact typed metadata to `b8g-cc --b8g-emit-mts` & `holo-inspect`.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "b8g-abi.hpp"

namespace stealify {

namespace detail {

inline const component_api_t *&active_api() {
  static const component_api_t *api = nullptr;
  return api;
}

template <size_t... Is>
struct IndexSeq {};

template <size_t N, size_t... Is>
struct MakeIndexSeq : MakeIndexSeq<N - 1, N - 1, Is...> {};

template <size_t... Is>
struct MakeIndexSeq<0, Is...> {
  using type = IndexSeq<Is...>;
};

template <typename T>
struct TypeTag;

template <>
struct TypeTag<void> {
  static constexpr component_type_t tag = COMPONENT_TYPE_VOID;
};
template <>
struct TypeTag<bool> {
  static constexpr component_type_t tag = COMPONENT_TYPE_BOOL;
  static bool read(const b8g::Args &a, int i) { return a.bool_val(i); }
  static void write(b8g::Args &a, bool v) { a.result(v); }
};
template <>
struct TypeTag<int32_t> {
  static constexpr component_type_t tag = COMPONENT_TYPE_I32;
  static int32_t read(const b8g::Args &a, int i) { return a.i32(i); }
  static void write(b8g::Args &a, int32_t v) { a.result(v); }
};
template <>
struct TypeTag<uint32_t> {
  static constexpr component_type_t tag = COMPONENT_TYPE_U32;
  static uint32_t read(const b8g::Args &a, int i) { return a.u32(i); }
  static void write(b8g::Args &a, uint32_t v) { a.result(v); }
};
template <>
struct TypeTag<int64_t> {
  static constexpr component_type_t tag = COMPONENT_TYPE_I64;
  static int64_t read(const b8g::Args &a, int i) { return a.i64(i); }
  static void write(b8g::Args &a, int64_t v) { a.result(v); }
};
template <>
struct TypeTag<uint64_t> {
  static constexpr component_type_t tag = COMPONENT_TYPE_U64;
  static uint64_t read(const b8g::Args &a, int i) { return a.u64(i); }
  static void write(b8g::Args &a, uint64_t v) { a.result(v); }
};
template <>
struct TypeTag<double> {
  static constexpr component_type_t tag = COMPONENT_TYPE_F64;
  static double read(const b8g::Args &a, int i) { return a.f64(i); }
  static void write(b8g::Args &a, double v) { a.result(v); }
};
template <>
struct TypeTag<const char *> {
  static constexpr component_type_t tag = COMPONENT_TYPE_STRING;
  static const char *read(const b8g::Args &a, int i) { return a.string(i); }
  static void write(b8g::Args &a, const char *s) {
    if (!s) { a.result("", 0u); return; }
    size_t n = 0;
    while (s[n] != '\0') ++n;
    a.result(s, n);
  }
};

template <typename FnPtr, FnPtr Fn>
struct FnBinder;

template <typename R, typename... Params, R (*Fn)(Params...)>
struct FnBinder<R (*)(Params...), Fn> {
  static constexpr uint8_t arity = static_cast<uint8_t>(sizeof...(Params));

  template <size_t... Is>
  static void invoke(b8g::Args &a, IndexSeq<Is...>) {
    if constexpr (TypeTag<R>::tag == COMPONENT_TYPE_VOID) {
      Fn(TypeTag<Params>::read(a, static_cast<int>(Is))...);
      a.result();
    } else {
      TypeTag<R>::write(a, Fn(TypeTag<Params>::read(a, static_cast<int>(Is))...));
    }
  }

  static void trampoline(component_args_t *raw) {
    b8g::Args a(raw, active_api());
    invoke(a, typename MakeIndexSeq<sizeof...(Params)>::type{});
  }

  static void bind(b8g::Module &mod, const char *name) {
    if constexpr (sizeof...(Params) == 0) {
      component_fast_call_def_t def = {
          name, nullptr, trampoline, TypeTag<R>::tag, 0, nullptr, false};
      mod.fast_method(def);
    } else {
      static constexpr component_type_t kParams[sizeof...(Params)] = {
          TypeTag<Params>::tag...};
      component_fast_call_def_t def = {
          name, nullptr, trampoline, TypeTag<R>::tag, arity, kParams, false};
      mod.fast_method(def);
    }
  }
};

} // namespace detail

class ExportModule : public b8g::Module {
public:
  ExportModule(component_module_t *mod, const component_api_t *api)
      : b8g::Module(mod, api) {}

  template <auto Fn>
  void fn(const char *name) {
    detail::FnBinder<decltype(Fn), Fn>::bind(*this, name);
  }
};

} // namespace stealify

#define STEALIFY_MODULE(name, mod_var)                                         \
  static void _stealify_init_##name(stealify::ExportModule &mod_var);          \
  static int _stealify_raw_init_##name(component_env_t *env,                   \
                                       component_module_t *exports,            \
                                       const component_api_t *api) {           \
    (void)env;                                                                 \
    if (!b8g_api_is_compatible(api, 1)) return -1;                             \
    stealify::detail::active_api() = api;                                      \
    stealify::ExportModule mod(exports, api);                                  \
    _stealify_init_##name(mod);                                                \
    return 0;                                                                  \
  }                                                                            \
  COMPONENT_MODULE(name, _stealify_raw_init_##name)                            \
  static void _stealify_init_##name(stealify::ExportModule &mod_var)
