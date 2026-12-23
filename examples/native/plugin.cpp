// C++ side of examples/native/main.gs.
//   g++ -std=c++17 -O3 -fPIC -shared -Isrc/runtime examples/native/plugin.cpp -o examples/native/libdemo.so
// Every argument is a view of the VM's memory: writing through it changes the G# value.
#include "gs_native.h"
#include <cctype>
#include <cmath>

static double Hypot(double x, double y) { return std::hypot(x, y); }

static void Increment(int32_t& counter) { ++counter; }                      // mut &int

static void Scale(gs::array<int32_t> a, int32_t k) {                        // int[]: changed in place
    for (size_t i = 0; i < a.size(); ++i) a[i] *= k;
}

static int64_t CountUpper(gs::str s) {                                      // String: no copy
    int64_t n = 0;
    for (char c : s) n += std::isupper((unsigned char)c) != 0;
    return n;
}

static void Move(gs::object self, int32_t dx, int32_t dy) {                 // instance native: `self` is the object
    self.get<int32_t>(0) += dx;                                             // field 0: x
    self.get<int32_t>(1) += dy;                                             // field 1: y
}

static gsnative::Result<int64_t> Factorial(int32_t n) {
    if (n < 0 || n > 20) return gsnative::Result<int64_t>::Err("factorial: n must be 0..20");
    int64_t r = 1;
    for (int i = 2; i <= n; ++i) r *= i;
    return gsnative::Result<int64_t>::Ok(r);
}

GS_PLUGIN {
    reg.add<&Hypot>("Native.Hypot");
    reg.add<&Increment>("Native.Increment");
    reg.add<&Scale>("Native.Scale");
    reg.add<&CountUpper>("Native.CountUpper");
    reg.add<&Factorial>("Native.Factorial");
    reg.add<&Move>("Point.Move");
}
