import System;
public struct Vec { public int x; public int y; public Vec(int a, int b) { x = a; y = b; } public fn Sum() -> int { return x + y; } public fn Inc() { x++; y++; } };
public struct Seg { public Vec a; public Vec b; public int len = 0; };
public class Holder { public Vec v; public Holder() { v = Vec{1, 2}; } };
public class Structs {
    static fn Twice(Vec p) -> Vec { p.x = p.x * 2; p.y = p.y * 2; return p; }
    static fn Mutate(Vec p) { p.x = 999; }
    public static fn Main() {
        Vec a = Vec{3, 4};
        Vec b = a;
        b.x = 10;
        print(a.x + " " + b.x);
        Mutate(a);
        print(a.x);
        Vec c = Twice(a);
        print(a.x + " " + c.x + " " + c.y);
        a.Inc(); print(a.Sum());
        Holder h = new Holder();
        Vec w = h.v; w.x = 50;
        print(h.v.x + " " + w.x);
        h.v.x = 7; h.v.y += 5;
        print(h.v.Sum());
        Seg s; s.a.x = 4; s.b = a;
        Seg t = s; t.a.x = 100; t.b.y = 200;
        print(s.a.x + " " + s.b.y + " " + t.a.x + " " + t.b.y + " " + s.len);
        long tot = 0;
        for (int i = 0; i < 200000; i++) { Vec q = Vec{i, 1}; Vec r = q; r.y = 2; tot += q.y + r.Sum(); }
        print(tot);
    }
}
