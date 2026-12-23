// 02_strings: string methods, interpolation, iteration, chars, escapes.
fn main() {
    String s = "  Hello, World  ";
    print("[" + s.Trim() + "]", s.TrimStart().Length(), s.TrimEnd().Length());
    String h = "Hello, World";
    print(h.ToUpper(), h.ToLower(), h.Reverse(), "abc".Capitalize());
    print(h.Contains("World"), h.StartsWith("Hell"), h.EndsWith("d"), "".IsEmpty(), "  ".IsBlank());
    print(h.IndexOf("o"), h.LastIndexOf("o"), h.Count("l"), h.CompareTo("Hello"));
    print(h.Substring(7), h.Substring(0, 5), h.CharAt(1));
    print("ab".Repeat(3), "7".PadLeft(3, "0"), "x".PadRight(4, "-") + "|");
    print(h.Replace("l", "L"), h.ReplaceFirst("l", "_"), h.Insert(5, "!"), h.Remove(5));
    print("AbC".EqualsIgnoreCase("aBc"), "x".Equals("y"));

    String[] parts = "a,b,,c".Split(",");
    print(parts.Length, parts[0], parts[3]);
    char[] cs = "hey".ToChars();
    print(cs.Length, cs[0], cs[2]);
    print("42".ToInt() + 1, "2.5".ToDouble() * 2.0, "true".ToBool());

    int n = 7; double d = 1.5;
    print($"n={n} d={d} first={h.Substring(0, 5)} c={'x'}");
    print("tab:\t| esc:\x41\u0042 | quote:\"", "mixed " + n + " " + d + " " + true);
    print(r"raw \n stays");
    for (char c in "hi") { print(c, end: "."); }
    print();
}
