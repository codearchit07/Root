import System;
public class Counter { public int N; public Counter(int n) { this.N = n; } public fn Next() -> int { N = N + 1; return N; } }
public class Registry {
    public static Counter Shared = new Counter(5);
    public static int[] Table = new int[4];
    public static String[] Names = new String[2];
    static { Table[0] = 10; Table[3] = 40; Names[1] = "second"; }
}
public class StaticObjects {
    public static fn Main() {
        int first = Registry.Shared.Next();
        int second = Registry.Shared.Next();
        print(first + " " + second);
        print(Registry.Table.Length + " " + Registry.Table[0] + " " + Registry.Table[1] + " " + Registry.Table[3]);
        print(Registry.Names[1] + " " + (Registry.Names[0] == ""));
    }
}
