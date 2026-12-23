import System;
public class StringBuiltins {
    public static fn Main() {
        char a = '\b'; char b = '\x41'; char c = '\u0042';
        print(a + " " + b + " " + c);
        String s = "  hi  ";
        print("[" + s.TrimStart() + "][" + s.TrimEnd() + "]" + s.IsBlank());
        print("ab".Repeat(3) + " " + "abc".Reverse() + " " + "banana".Count("an"));
        print("7".PadLeft(3, "0") + " " + "x".PadRight(3, ".") + " " + "hello".Capitalize() + " " + "AbC".EqualsIgnoreCase("aBc"));
        print("a\tb");
    }
}
