#pragma once
// VM side of the native interface: the function table, the built-ins and System.load.
#include "runtime/gs_native.h"
#include <dlfcn.h>
#include <unordered_map>

namespace gshost {
struct Entry { std::string sig; gs::Thunk fn; };
inline std::unordered_map<std::string, Entry>& table() { static std::unordered_map<std::string, Entry> t; return t; }
inline bool& failed() { static thread_local bool b = false; return b; }
inline std::string& error() { static thread_local std::string s; return s; }
inline void addRaw(void*, const char* name, const char* sig, gs::Thunk fn) { table()[name] = { sig, fn }; }

inline gsnative::Result<bool> load(gs::str path) {
    void* h = dlopen(std::string(path).c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) return gsnative::Result<bool>::Err(dlerror());
    auto init = reinterpret_cast<void (*)(gs::Registry&)>(dlsym(h, "gs_register"));
    if (!init) { dlclose(h); return gsnative::Result<bool>::Err(std::string(path) + " has no gs_register"); }
    gs::Registry reg{ nullptr, &addRaw }; init(reg);
    return gsnative::Result<bool>::Ok(true);
}
inline bool lastFailed() { return failed(); }
inline std::string lastError() { return error(); }

inline void registerBuiltins() {
    gs::Registry reg{ nullptr, &addRaw };
    reg.add<&load>("NativeLib.Load");
    reg.add<&lastFailed>("NativeLib.Failed");
    reg.add<&lastError>("NativeLib.Error");
}
}  // namespace gshost
