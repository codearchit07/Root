import System;
public class Box { public int v = 1; public fn Add(mut &int t) { t = t + v; v = 100; } }
public class MutRefSemantics {
    static fn Alias(mut &int a, mut &int b) { a = 10; print(b); }
    static fn Boom(mut &int x) { x = 99; }
    static fn Loop(mut &int s, int n) { for (int i = 0; i < n; i++) { s += i; s++; } }
    public static fn Main() {
        int n = 1;
        int n2 = 0; Alias(mut &n, mut &n2);   // aliasing one variable twice is now error GS0221 (errors/BorrowMutTwice.gs)
        int k = 0;
        Boom(mut &k); print("caught " + k);
        int s = 0; Loop(mut &s, 4); print(s);
        Box b = new Box(); int t = 5; b.Add(mut &t); print(t + " " + b.v);
        print(Alias2());
    }
    static fn Alias2() -> int { int z = 3; Bump(mut &z); return z; }
    static fn Bump(mut &int q) { q *= 2; }
}
