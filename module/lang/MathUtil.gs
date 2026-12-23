// lang/MathUtil.gs — small numeric helpers on top of the built-in Math functions.
package lang;

public static class MathUtil {
    public static fn Min<T>(T a, T b) -> T { return b < a ? b : a; }
    public static fn Max<T>(T a, T b) -> T { return a < b ? b : a; }
    public static fn Clamp<T>(T v, T lo, T hi) -> T {
        if (v < lo) return lo;
        if (v > hi) return hi;
        return v;
    }
    public static fn Lerp(double a, double b, double t) -> double { return a + (b - a) * t; }
    public static fn Gcd(int a, int b) -> int {
        if (a < 0) a = 0 - a;
        if (b < 0) b = 0 - b;
        while (b != 0) {
            int t = a % b;
            a = b;
            b = t;
        }
        return a;
    }
    public static fn Lcm(int a, int b) -> int {
        if (a == 0 || b == 0) return 0;
        int g = MathUtil.Gcd(a, b);
        int r = (a / g) * b;
        if (r < 0) r = 0 - r;
        return r;
    }
    public static fn IsPrime(int n) -> bool {
        if (n < 2) return false;
        for (int i = 2; i * i <= n; i++) { if (n % i == 0) return false; }
        return true;
    }
    public static fn Factorial(int n) -> long {
        long r = 1;
        for (int i = 2; i <= n; i++) { r = r * i; }
        return r;
    }
}
