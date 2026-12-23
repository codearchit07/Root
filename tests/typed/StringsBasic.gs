import System;
public class Strings {
    static fn repeat(String s, int n) -> String {
        String r = "";
        for (int i = 0; i < n; i++) { r += s; }
        return r;
    }
    static fn describe(int n) -> String {
        if (n < 0) return "negative";
        String kind = n % 2 == 0 ? "even" : "odd";
        return "n=" + n + " is " + kind;
    }
    static fn countChar(String s, char c) -> int {
        int k = 0;
        for (int i = 0; i < s.Length(); i++) { if (s[i] == c) k++; }
        return k;
    }
    static fn join(String a, String b) -> String { return a + "-" + b; }
    static fn same(String a, String b) -> bool { return a == b; }
    static fn fizz(int n) -> String {
        String out = "";
        for (int i = 1; i <= n; i++) {
            if (i % 15 == 0) out += "FizzBuzz ";
            else if (i % 5 == 0) out += "Buzz ";
            else if (i % 3 == 0) out += "Fizz ";
            else out += i + " ";
        }
        return out;
    }
    public static fn Main() {
        print("hello");
        String a = "foo"; String b = "bar";
        print(a + b);
        print(a + 1 + 2);
        print("pi~" + 3.5);
        print("flag=" + true);
        print(repeat("ab", 4));
        print(describe(7)); print(describe(-3)); print(describe(10));
        print(countChar("mississippi", 's'));
        print(join(a, b));
        print(same("x" + "y", "xy")); print(same(a, b)); print(a != b);
        print(a.Length() + b.Length());
        print(fizz(15));
        String s = "";
        for (int i = 0; i < 5; i++) { s = s + i + ","; }
        print(s);
        String t = a; t += "!"; print(t); print(a);
        print("a" + "b" + "c" + "d");
        long big = 10000000000; print("big=" + big);
        char c = 'z'; print("c=" + c);
    }
}
