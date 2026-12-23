import System;
public class Base { public static int Count = 0; public static String Log = "b"; static { Log += "1"; } public int id; public Base() { Count++; id = Count; } }
public class Derived : Base { public static long Total = 5; public static double Ratio = 0.5; static { Log += "d"; } public Derived() { Total += id; } }
public class Lazy { public static int V = Mark("lazy"); public static fn Mark(String s) -> int { print("init " + s); return 7; } public static fn Twice() -> int { return V * 2; } }
public class Pure { public static fn Sq(int x) -> int { return x * x; } }
public class Statics {
    public static int Hits = 0;
    public static int[] Buf = new int[3];
    static { print("entry init"); Buf[1] = 4; }
    public static fn Main() {
        print("main");
        print(Lazy.Twice());
        print(Lazy.V);
        Derived a = new Derived(); Derived b = new Derived();
        print(Base.Count + " " + Derived.Total + " " + Base.Log + " " + Derived.Count);
        Derived.Count += 10; Base.Count--; Derived.Ratio *= 3.0;
        print(Base.Count + " " + Derived.Ratio);
        Hits++; Hits += 2; Buf[2] = Hits + Buf[1];
        print(Hits + " " + Buf[2] + " " + Pure.Sq(9));
        int i = 0;
        while (i < 100000) { Hits++; i++; }
        print(Hits);
    }
}
