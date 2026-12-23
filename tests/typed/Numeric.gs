import System;
public class Numeric {
    static fn gcd(long a, long b) -> long { while (b != 0) { long t = a % b; a = b; b = t; } return a; }
    static fn collatz(long n) -> int { int steps = 0; while (n != 1) { if (n % 2 == 0) n = n / 2; else n = 3 * n + 1; steps++; } return steps; }
    static fn mandel(double cr, double ci) -> double {
        double zr = 0.0; double zi = 0.0; int i = 0;
        while (i < 50 && zr * zr + zi * zi <= 4.0) { double t = zr * zr - zi * zi + cr; zi = 2.0 * zr * zi + ci; zr = t; i++; }
        return (double)i;
    }
    static fn abs(int x) -> int { return x < 0 ? -x : x; }
    static fn isPrime(int n) -> bool {
        if (n < 2) return false;
        for (int d = 2; d * d <= n; d++) { if (n % d == 0) return false; }
        return true;
    }
    public static fn Main() {
        print(gcd(1071, 462));
        print(collatz(27));
        print(mandel(-0.5, 0.5));
        print(mandel(1.0, 1.0));
        print(abs(-42) + abs(17));
        int count = 0;
        for (int n = 0; n < 200; n++) { if (isPrime(n)) count++; }
        print(count);
        int total = 0;
        for (int i = 0; i < 100; i++) { if (i % 3 == 0) continue; if (i > 50) break; total += i; }
        print(total);
        long big = 1; for (int k = 0; k < 40; k++) big *= 2; print(big);
        float f = 1.5; f = f * 3; print(f);
        int fromD = (int)3.99; print(fromD);
        double fromI2 = 7 / 2.0; print(fromI2);
        char c = 'A'; c += 2; print((int)c);
        int sh = 1; sh = sh << 4; print(sh);
        uint ushr = 0x80000000; print(ushr >> 31);
        int neg = -16; print(neg >> 2);
        int p = 5; int q = p++ + ++p; print(q); print(p);
        int w = 0; for (int i in 0..5) { w += i; } print(w);
        bool t = true; bool f2 = !t || (p > 3 && w == 10); print(f2);
        print(1000000 * 1000000);
        print(2147483647 + 1);
    }
}
