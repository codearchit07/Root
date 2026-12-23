fn main() {
    String s = "  Hello, World  ";
    print("[" + s.Trim() + "][" + s.TrimStart() + "][" + s.TrimEnd() + "]");
    String h = "Hello, World";
    print(h.ToUpper(), h.ToLower(), h.Reverse(), "abc".Capitalize());
    print(h.Contains("World"), h.StartsWith("Hell"), h.EndsWith("d"), h.IsEmpty(), "".IsEmpty(), "  ".IsBlank());
    print(h.IndexOf("o"), h.IndexOf("o", 5), h.LastIndexOf("o"), h.IndexOf("zz"), h.Count("l"));
    print(h.Substring(7), h.Substring(0, 5), h.CharAt(1), h.CompareTo("Hello"), h.CompareTo("Help"), "b".CompareTo("b"));
    print("ab".Repeat(3), "7".PadLeft(3, "0"), "x".PadRight(4, "-") + "|", "7".PadLeft(3) + "|", "abc".PadLeft(2));
    print(h.Replace("l", "L"), h.ReplaceFirst("l", "_"), h.Insert(5, "!"), h.Remove(5), h.Remove(0, 7));
    print("AbC".EqualsIgnoreCase("aBc"), "x".Equals("x"), "x".Equals("y"));
    String[] parts = "a,b,,c".Split(",");
    print(parts.Length, parts[0], parts[1], "[" + parts[2] + "]", parts[3]);
    char[] cs = "hey".ToChars();
    print(cs.Length, cs[0], cs[2]);
    print("42".ToInt() + 1, "9000000000".ToLong() + 1, "2.5".ToDouble() * 2.0, "true".ToBool(), "no".ToBool());
    print('e' in h, "lo, W" in h, 'z' in h);
    int n = 7; double d = 1.5;
    print($"n={n} d={d} s={h.Substring(0, 5)} c={'x'}");
    print(str(n) + str(true) + str('c'), str(d));
    long tot = 0;
    for (int i = 0; i < 20000; i++) {
        String line = "k" + i + "=v" + (i * 2) + ";x";
        String[] kv = line.Split("=");
        tot += kv[0].Length() + kv[1].Substring(1).ToInt() + line.Replace(";", "").Length();
    }
    print(tot);
    print("abc".CharAt(5));
}
