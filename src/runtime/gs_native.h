#pragma once
// G# native interface (included by plug-ins AND the VM). Nothing is copied: strings, arrays and objects are views of
// the VM's own memory, `mut &T` is a real C++ reference. Register with `reg.add<&function>("Class.method")`; the
// signature is read from the C++ type and checked against the G# declaration when the call is first made.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include "gs_native_abi.h"

namespace gs {

struct Cell { uint8_t tag; uint8_t pad[7]; uint64_t bits; void* aux; };     // one VM value slot
struct Arg  { union { int64_t i; double f; void* p; }; uint64_t n; };
using  Thunk = void (*)(const Arg* in, Arg* out);                           // out[1] carries an error message

using str = std::string_view;
template <class T> class array {                                            // elements are VM cells, so use [], not T*
    Cell* d_; size_t n_;
public:
    static_assert(std::is_arithmetic_v<T>, "native arrays hold numbers, bool or char");
    array(Cell* d, size_t n) : d_(d), n_(n) {}
    size_t size() const { return n_; }
    T& operator[](size_t i) const { typedef T __attribute__((__may_alias__)) A; return *reinterpret_cast<A*>(&d_[i].bits); }
};
class object {                                                              // fields in declaration order, base class first
    Cell* f_; size_t n_;
public:
    object(Cell* f, size_t n) : f_(f), n_(n) {}
    size_t fields() const { return n_; }
    template <class T> T& get(size_t i) const { typedef T __attribute__((__may_alias__)) A; return *reinterpret_cast<A*>(&f_[i].bits); }
};

namespace detail {
template <class T> struct Code;
#define GS_CODE(T, S) template <> struct Code<T> { static std::string get() { return S; } };
GS_CODE(void, "v") GS_CODE(bool, "bool") GS_CODE(char16_t, "char") GS_CODE(int8_t, "i8") GS_CODE(uint8_t, "u8")
GS_CODE(int16_t, "i16") GS_CODE(uint16_t, "u16") GS_CODE(int32_t, "i32") GS_CODE(uint32_t, "u32") GS_CODE(int64_t, "i64")
GS_CODE(uint64_t, "u64") GS_CODE(float, "f32") GS_CODE(double, "f64") GS_CODE(str, "str") GS_CODE(std::string, "str")
GS_CODE(object, "obj")
#undef GS_CODE
template <class T> struct Code<array<T>> { static std::string get() { return "[" + Code<std::remove_const_t<T>>::get(); } };
template <class T> struct Code<T&> { static std::string get() { return "&" + Code<T>::get(); } };
template <class T> struct Code<gsnative::Result<T>> { static std::string get() { return Code<T>::get() + "!"; } };

template <class T> struct Get {
    static T from(const Arg& a) {
        if constexpr (std::is_floating_point_v<T>) return (T)a.f;
        else return (T)a.i;
    }
};
template <class T> struct Get<T&> { static T& from(const Arg& a) { return *static_cast<T*>(a.p); } };
template <> struct Get<str> { static str from(const Arg& a) { return str(static_cast<const char*>(a.p), (size_t)a.n); } };
template <> struct Get<object> { static object from(const Arg& a) { return object(static_cast<Cell*>(a.p), (size_t)a.n); } };
template <class T> struct Get<array<T>> { static array<T> from(const Arg& a) { return array<T>(static_cast<Cell*>(a.p), (size_t)a.n); } };

inline std::string& scratch() { static thread_local std::string s; return s; }      // keeps a returned string alive
template <class R> void put(Arg* out, R&& r) {
    using T = std::decay_t<R>;
    if constexpr (std::is_same_v<T, std::string>) { scratch() = std::forward<R>(r); out->p = scratch().data(); out->n = scratch().size(); }
    else if constexpr (std::is_same_v<T, str>) { out->p = const_cast<char*>(r.data()); out->n = r.size(); }
    else if constexpr (std::is_floating_point_v<T>) out->f = r;
    else out->i = (int64_t)r;
}
template <class T> struct IsResult : std::false_type {};
template <class T> struct IsResult<gsnative::Result<T>> : std::true_type {};

template <auto F, class Sig = decltype(F)> struct Bind;
template <auto F, class R, class... A> struct Bind<F, R (*)(A...)> {
    static std::string sig() { std::string s; ((s += Code<A>::get() + ","), ...); return s + ">" + Code<R>::get(); }
    template <size_t... I> static void call(const Arg* in, Arg* out, std::index_sequence<I...>) {
        if constexpr (std::is_void_v<R>) F(Get<A>::from(in[I])...);
        else if constexpr (IsResult<R>::value) {
            R r = F(Get<A>::from(in[I])...);
            if (r.ok) put(out, std::move(r.value));
            else { static thread_local std::string e; e = std::move(r.error); out[1].p = e.data(); out[1].n = e.size(); }
        } else put(out, F(Get<A>::from(in[I])...));
    }
    static void thunk(const Arg* in, Arg* out) { call(in, out, std::index_sequence_for<A...>{}); }
};
}  // namespace detail

struct Registry {                                                            // plain data: safe across compilers
    void* host;
    void (*addRaw)(void* host, const char* name, const char* sig, Thunk fn);
    template <auto F> void add(const char* name) { addRaw(host, name, detail::Bind<F>::sig().c_str(), &detail::Bind<F>::thunk); }
};
}  // namespace gs

// every plug-in defines this
#define GS_PLUGIN extern "C" void gs_register(gs::Registry& reg)
