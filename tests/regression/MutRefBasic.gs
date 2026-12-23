import System;
public struct V { public int a; public int b; };
public class Cnt { public int n; }
public class MutRefBasic {
    static fn Inc(mut &int x) { x = x + 1; }
    static fn Swap(mut &int a, mut &int b) { int t = a; a = b; b = t; }
    static fn Show(&int v) -> int { return v * 2; }
    static fn Twice(mut &int y) { Inc(mut &y); Inc(mut &y); }
    static fn Bump(mut &V v) { v.a = v.a + 10; }
    public static fn Main() {
        int n = 5;
        Inc(mut &n);
        print(n);
        int p = 1; int q = 2;
        Swap(mut &p, mut &q);
        print(p + " " + q);
        print(Show(&n));
        Twice(mut &n);
        print(n);
        Cnt c = new Cnt(); c.n = 40;
        Inc(mut &c.n);
        print(c.n);
        int[] arr = new int[2]; arr[1] = 7;
        Inc(mut &arr[1]);
        print(arr[1]);
        V s{1, 2};
        Bump(mut &s);
        print(s.a);
    }
}
