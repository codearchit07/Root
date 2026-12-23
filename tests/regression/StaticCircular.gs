import System;
public class CA { public static int X = CB.Y + 1; }
public class CB { public static int Y = CA.X + 1; }
public class SelfRef { public static int V = SelfRef.W + 3; public static int W = 4; }
public class StaticCircular {
    public static fn Main() {
        // CA starts: CB sees CA.X still at its default (0) -> Y = 1, then X = 2. No recursion, no hang.
        print(CA.X + " " + CB.Y);
        // A class reading its own later field during init sees the default.
        print(SelfRef.V + " " + SelfRef.W);
    }
}
