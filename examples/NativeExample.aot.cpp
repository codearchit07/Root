// Native implementation of NativeExample.gs for AOT builds — plain C++, no G# types.
// Include the generated interface (<program>.native.h); gsc lists this file as a source to compile.
#include "NativeExample.native.h"
#include "../src/runtime/gs_native_abi.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace native {
int32_t NativeMath_MultiplyAdd(int32_t a, int32_t b, int32_t c) { return a * b + c; }
double NativeMath_Hypot(double x, double y) { return std::hypot(x, y); }
std::string NativeMath_Repeat(const std::string& s, int32_t n) {
    std::string out;
    for (int32_t i = 0; i < n; ++i) out += s;
    return out;
}
double NativeMath_Clamp(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
bool NativeMath_IsPrime(int32_t n) {
    if (n < 2) return false;
    for (int64_t i = 2; i * i <= n; ++i) if (n % i == 0) return false;
    return true;
}
gsnative::Result<int64_t> NativeMath_Factorial(int32_t n) {
    if (n < 0) return gsnative::Result<int64_t>::Err("factorial: negative input");
    int64_t r = 1;
    for (int64_t i = 2; i <= n; ++i) r *= i;
    return gsnative::Result<int64_t>::Ok(r);
}

std::string StringUtils_ToUpper(const std::string& s) { std::string t = s; for (auto& c : t) c = (char)std::toupper((unsigned char)c); return t; }
std::string StringUtils_ToLower(const std::string& s) { std::string t = s; for (auto& c : t) c = (char)std::tolower((unsigned char)c); return t; }
std::string StringUtils_Reverse(const std::string& s) { return std::string(s.rbegin(), s.rend()); }
int32_t StringUtils_IndexOf(const std::string& haystack, const std::string& needle) {
    auto pos = haystack.find(needle);
    return pos == std::string::npos ? -1 : (int32_t)pos;
}
bool StringUtils_StartsWith(const std::string& s, const std::string& prefix) { return s.rfind(prefix, 0) == 0; }

double ArrayUtils_Sum(const std::vector<double>& arr) { double s = 0; for (double v : arr) s += v; return s; }
gsnative::Result<double> ArrayUtils_Average(const std::vector<double>& arr) {
    if (arr.empty()) return gsnative::Result<double>::Err("average: empty array");
    return gsnative::Result<double>::Ok(ArrayUtils_Sum(arr) / (double)arr.size());
}
gsnative::Result<double> ArrayUtils_Max(const std::vector<double>& arr) {
    if (arr.empty()) return gsnative::Result<double>::Err("max: empty array");
    return gsnative::Result<double>::Ok(*std::max_element(arr.begin(), arr.end()));
}
std::vector<double> ArrayUtils_SortAsc(const std::vector<double>& arr) {
    std::vector<double> out = arr;
    std::sort(out.begin(), out.end());
    return out;
}

Player_State NativeFactory_MakePlayer(const std::string& name, int32_t hp) { return Player_State{name, hp, 0}; }
std::string NativeFactory_SerializePlayer(const Player_State& p) {
    return "Player{" + p.playerName + " hp=" + std::to_string(p.Hp) + " score=" + std::to_string(p.score) + "}";
}

// instance natives see a copy of the object's fields (State) and write changes back
void NativeCounter_Increment(NativeCounter_State* self) { self->_count++; }
void NativeCounter_Decrement(NativeCounter_State* self) { self->_count--; }
int32_t NativeCounter_Value(NativeCounter_State* self) { return self->_count; }
void NativeCounter_Reset(NativeCounter_State* self) { self->_count = 0; }
}
