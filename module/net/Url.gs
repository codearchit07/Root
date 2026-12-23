// net/Url.gs — parse "scheme://host[:port]/path?query#fragment" and percent-encode/decode text.
package net;

public class Url {
    public String Scheme = "";
    public String Host = "";
    public int Port = 0;
    public String Path = "/";
    public String Query = "";
    public String Fragment = "";

    public static fn Parse(String text) -> Url {
        Url u = new Url();
        String rest = text;
        int p = rest.IndexOf("://");
        if (p >= 0) {
            u.Scheme = rest.substringRange(0, p);
            rest = rest.Substring(p + 3);
        }
        int h = rest.IndexOf("#");
        if (h >= 0) {
            u.Fragment = rest.Substring(h + 1);
            rest = rest.substringRange(0, h);
        }
        int q = rest.IndexOf("?");
        if (q >= 0) {
            u.Query = rest.Substring(q + 1);
            rest = rest.substringRange(0, q);
        }
        int s = rest.IndexOf("/");
        String authority = rest;
        if (s >= 0) {
            authority = rest.substringRange(0, s);
            u.Path = rest.Substring(s);
        }
        int c = authority.LastIndexOf(":");
        if (c >= 0) {
            u.Host = authority.substringRange(0, c);
            u.Port = authority.Substring(c + 1).ToInt();
        } else {
            u.Host = authority;
        }
        if (u.Port == 0) {
            if (u.Scheme == "https") u.Port = 443;
            else u.Port = 80;
        }
        return u;
    }

    public fn PathAndQuery() -> String {
        if (this.Query.Length() == 0) return this.Path;
        return this.Path + "?" + this.Query;
    }

    public override fn ToString() -> String {
        String r = this.Scheme + "://" + this.Host + ":" + this.Port + this.Path;
        if (this.Query.Length() > 0) r = r + "?" + this.Query;
        if (this.Fragment.Length() > 0) r = r + "#" + this.Fragment;
        return r;
    }

    // Percent-encode every byte except A-Z a-z 0-9 - _ . ~
    public static fn Encode(String s) -> String {
        String hex = "0123456789ABCDEF";
        String r = "";
        for (int i = 0; i < s.Length(); i++) {
            int b = s.CharAt(i);
            bool safe = (b >= 48 && b <= 57) || (b >= 65 && b <= 90) || (b >= 97 && b <= 122) || b == 45 || b == 95 || b == 46 || b == 126;
            if (safe) r = r + s.substringRange(i, i + 1);
            else r = r + "%" + hex.substringRange(b / 16, b / 16 + 1) + hex.substringRange(b % 16, b % 16 + 1);
        }
        return r;
    }

    public static fn Decode(String s) -> String {
        String r = "";
        int i = 0;
        while (i < s.Length()) {
            String ch = s.substringRange(i, i + 1);
            if (ch == "%" && i + 2 < s.Length() + 0 && i + 2 <= s.Length() - 1 + 0) {
                int v = Url.HexVal(s.CharAt(i + 1)) * 16 + Url.HexVal(s.CharAt(i + 2));
                r = r + String.FromCodePoint(v);   // byte values < 128 only; higher bytes need Bytes API
                i = i + 3;
            } else if (ch == "+") {
                r = r + " ";
                i = i + 1;
            } else {
                r = r + ch;
                i = i + 1;
            }
        }
        return r;
    }

    private static fn HexVal(char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return 0;
    }
}
