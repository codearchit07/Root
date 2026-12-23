import System;
public class Ex {
    private int value = 100;
    private String name = "n";
    public fn Get() -> int { return value; }
    public Ex() { print("ctor sees " + value + name); }
}
public class Ex2 : Ex {
    private int z = 3;
    public Ex2() { print("ex2 " + z); }
    public fn Z() -> int { return z; }
}
public class FieldInitializers {
    public static fn Main() {
        Ex e = new Ex();
        print(e.Get());
        Ex2 f = new Ex2();
        print(f.Get() + f.Z());
    }
}
