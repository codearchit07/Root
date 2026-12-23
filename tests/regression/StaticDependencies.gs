import System;
public class Tracker { public static int Hits = 0; public static fn Hit(int v) -> int { Hits = Hits + 1; return v; } }
public class Chain {
    public static int A = Tracker.Hit(1);
    public static int B = A + 1;          // refers to an earlier field of the same class
    public static int C = B * 10 + A;
    public static int D = Over.Base + 5;  // cross-class dependency, initialised on demand
}
public class Over { public static int Base = Tracker.Hit(100); }
public class Once { public static int V = Tracker.Hit(7); }
public class StaticDependencies {
    public static fn Main() {
        print(Chain.A + " " + Chain.B + " " + Chain.C + " " + Chain.D);
        int sum = 0;
        for (int i = 0; i < 1000; i++) { sum = sum + Once.V; }          // repeated access: initialised exactly once
        print(sum + " " + Tracker.Hits);
        Once.V = 9; print(Once.V + " " + Tracker.Hits);               // writes keep working after init
    }
}
