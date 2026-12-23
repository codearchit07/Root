import System;
public struct My { public int a = 7; public int b; public My() { print("Hi " + a); } };
public struct P2 { public int x; public int y; public P2(int v) { x = v; y = v * 2; } };
public class StructConstructors {
    public static fn Main() {
        My m;
        print(m.a);
        My n{};
        My o = My{};
        P2 p = P2{5};
        print(p.x + " " + p.y);
        My q = m;
        q.a = 9;
        print(m.a + " " + q.a);
    }
}
