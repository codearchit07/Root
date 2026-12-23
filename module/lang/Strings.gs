// lang/Strings.gs — static string helpers (the instance methods — Trim, PadLeft, Repeat, Split ... — live on String itself).
package lang;

public static class Strings {

    public static fn Join(String[] parts, String sep) -> String {
        String r = "";
        for (int i = 0; i < parts.Length; i++) {
            if (i > 0) r = r + sep;
            r = r + parts[i];
        }
        return r;
    }

    // Left/right-most n bytes.
    public static fn Left(String s, int n) -> String { if (n >= s.Length()) return s; return s.substringRange(0, n); }
    public static fn Right(String s, int n) -> String { if (n >= s.Length()) return s; return s.Substring(s.Length() - n); }

    public static fn Between(String s, String open, String close) -> String {
        int a = s.IndexOf(open);
        if (a < 0) return "";
        int from = a + open.Length();
        int b = s.IndexOf(close, from);
        if (b < 0) return "";
        return s.substringRange(from, b);
    }

    public static fn Truncate(String s, int max) -> String {
        if (s.Length() <= max) return s;
        return s.substringRange(0, max) + "...";
    }

    public static fn RemovePrefix(String s, String prefix) -> String { if (s.StartsWith(prefix)) return s.Substring(prefix.Length()); return s; }
    public static fn RemoveSuffix(String s, String suffix) -> String { if (s.EndsWith(suffix)) return s.substringRange(0, s.Length() - suffix.Length()); return s; }

    public static fn CountChar(String s, char c) -> int {
        int n = 0;
        for (int i = 0; i < s.Length(); i++) { if (s.CharAt(i) == c) n++; }
        return n;
    }

    public static fn IsDigits(String s) -> bool {
        if (s.Length() == 0) return false;
        for (int i = 0; i < s.Length(); i++) { char c = s.CharAt(i); if (c < '0' || c > '9') return false; }
        return true;
    }
}
