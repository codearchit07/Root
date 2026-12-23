// prelude/Math.gs: Math functions written in G#. `Math.Min(..)` is redirected here (see gs_prelude.h);
// the ones that need the C library (Sqrt, Sin, ...) stay native.
public static class Math__ {
    public static fn Min<T>(T a, T b) -> T { return b < a ? b : a; }
    public static fn Max<T>(T a, T b) -> T { return a < b ? b : a; }
    public static fn Abs<T>(T a) -> T {
        if constexpr (is_floating<T>()) { return a <= 0.0 ? 0.0 - a : a; }
        else { return a < 0 ? 0 - a : a; }
    }
    public static fn Sign<T>(T a) -> int {
        if constexpr (is_floating<T>()) { return a > 0.0 ? 1 : (a < 0.0 ? -1 : 0); }
        else { return a > 0 ? 1 : (a < 0 ? -1 : 0); }
    }
    public static fn Clamp<T>(T v, T lo, T hi) -> T { return v < lo ? lo : (v > hi ? hi : v); }
    public static fn PI() -> double { return 3.14159265358979323846; }
    public static fn E() -> double { return 2.71828182845904523536; }
    public static fn ToRadians(double degrees) -> double { return degrees * 3.14159265358979323846 / 180.0; }
    public static fn ToDegrees(double radians) -> double { return radians * 180.0 / 3.14159265358979323846; }
}
