import System;
public class EscapesOk {
    static fn Check(String n, bool c) { if (c) print("ok " + n); else print("FAIL " + n); }
    public static fn Main() {
        String esc = "\x1B"; String hexA = "\x41"; String unicodeEsc = "\u001B";
        Char escChar = '\x1B'; Char letterA = '\x41'; char lower = '\x61';
        Check("esc length", esc.Length() == 1);
        Check("esc code", esc.CharAt(0) == 27);
        Check("hexA", hexA == "A");
        Check("unicode esc", unicodeEsc == esc);
        Check("char esc", escChar == 27);
        Check("char A", letterA == 'A' && lower == 'a');
        Check("lower/upper hex", "\x1b" == esc && "\u001b" == esc && "\x4a" == "J" && "\x4A" == "J" && "\u004a" == "J");
        Check("exactly two digits", "\x411" == "A1");
        Check("exactly four digits", "\u00411" == "A1");
        Check("latin1 as utf8", "\u00E9" == "é" && "\xE9" == "é");
        Check("interpolated", $"a\x41{hexA}\u0042" == "aAAB");
        Check("classic escapes", "a\nb".Length() == 3 && "\t".Length() == 1 && "\\".Length() == 1 && "\"".Length() == 1 && "\0".Length() == 1 && "\r".CharAt(0) == 13);
        Check("b f v a", "\b".CharAt(0) == 8 && "\f".CharAt(0) == 12 && "\v".CharAt(0) == 11 && "\a".CharAt(0) == 7);
        Check("char classic", '\n' == 10 && '\'' == 39 && '\\' == 92 && '\b' == 8 && '\t' == 9 && '\r' == 13);
        Check("unknown escape unchanged", "\q" == "q");
        Check("no double decoding", "\\x41" == "\\" + "x41" && "\\x41".Length() == 4);
    }
}
