#pragma once
// Native plug-in ABI: no exceptions cross the boundary. A native that can fail is declared in G# as
//     public static native fn Factorial(int n) -> Result<long, String>;
// and implemented in C++ by returning gsnative::Result<T>. The host turns it into the G# Result value
// (Ok(v) / Err(message)); a C++ exception escaping a native is a bug in the plug-in and stops the program.
#include <string>
#include <utility>

namespace gsnative {
template <class T>
struct Result {
    bool        ok{false};
    T           value{};
    std::string error;
    static Result Ok(T v)                { Result r; r.ok = true; r.value = std::move(v); return r; }
    static Result Err(std::string msg)   { Result r; r.ok = false; r.error = std::move(msg); return r; }
};
}  // namespace gsnative
