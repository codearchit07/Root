import System;
// Run by vm_isolation_test.cpp in several VM instances: every VM must see a fresh, once-only initialisation.
public class StaticVmIsolation {
    public static int Calls = 0;
    public static fn Init() -> int { Calls = Calls + 1; return 100 + Calls; }
    public static int V = Init();
    public static fn Main() -> int { return V * 10 + Calls; }     // 1011 in a freshly initialised VM
}
