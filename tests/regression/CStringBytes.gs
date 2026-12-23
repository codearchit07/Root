import System;
public class CStringBytes {
    static fn Len(cstring s) -> int { return s.Length(); }
    public static fn Main() {
        cstring c = "héllo";
        String s = c;
        print(s);
        cstring d = s;
        print(Len(d));
        print(Len("abc"));
        print(c[1] == 195);
        cstring e = c + " w";
        print(e);
        String t = "ழ";
        cstring u = t;
        print(u.Length() + " " + t.Length());
    }
}
