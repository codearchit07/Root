import System;
public static class Alpha {
    static String Letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    public static fn Get() -> String { return Letters; }
    public static fn Len() -> int { return Letters.Length(); }
}
public class StaticStrings {
    public static String Greeting = "hello" + ", " + "world";
    public static fn Main() {
        print(Alpha.Get());
        print(Alpha.Len());
        print(Greeting);
    }
}
