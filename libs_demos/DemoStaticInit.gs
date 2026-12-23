// DemoStaticInit.gs — exercises the static { } class-initializer-
// block language feature directly (see lang/*.gs and io/File.gs for
// real-world uses of the same feature). The static block should run
// exactly once, the first time Counter is used — not when this file is
// parsed, not once per call, not once per instance.
import System;

class Counter {
    static {
        print("[static init] Counter class initialized");
    }

    public static int Total = 0;

    public static fn Tick() {
        Counter.Total = Counter.Total + 1;
    }
}

public class DemoStaticInit {
    public static fn Main(String[] args) -> int {
        print("before any Counter use");
        Counter.Tick();
        Counter.Tick();
        new Counter();
        Counter.Tick();
        new Counter();
        print("total ticks = " + Counter.Total);
        print("(the '[static init]' line above should appear exactly once, before the first tick)");
        return 0;
    }
}
