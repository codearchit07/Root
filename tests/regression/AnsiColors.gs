import System;
// ANSI terminal escape sequences built three ways: "\x1B", "\u001B" and (char)27 must agree.
public class AnsiColors {
    static fn Check(String n, bool c) { if (c) print("ok " + n); else print("FAIL " + n); }
    static fn Csi(String esc, String body) -> String { return esc + "[" + body + "m"; }
    public static fn Main() {
        String escHex = "\x1B"; String escUni = "\u001B";
        String escChr = "" + (char)27;
        Check("ESC three ways", escHex == escUni && escUni == escChr && escHex.Length() == 1 && escHex.CharAt(0) == 27);
        Check("CSI", escHex + "[" == "\x1B[" && Csi(escHex, "0") == "\x1B[0m");
        Check("foreground red", Csi(escHex, "31") == "\x1B[31m" && Csi(escChr, "31") == "\x1B[31m");
        Check("foreground bright", Csi(escHex, "92") == "\x1B[92m");
        Check("background blue", Csi(escHex, "44") == "\x1B[44m" && Csi(escUni, "44") == "\u001B[44m");
        Check("bold", Csi(escHex, "1") == "\x1B[1m");
        Check("reset", Csi(escHex, "0") == "\x1B[0m");
        Check("256 colour", Csi(escHex, "38;5;208") == "\x1B[38;5;208m");
        String line = "\x1B[1m\x1B[31mError\x1B[0m: \x1B[44m\x1B[93mwarn\x1B[0m";
        String built = Csi(escChr, "1") + Csi(escChr, "31") + "Error" + Csi(escChr, "0") + ": " + Csi(escChr, "44") + Csi(escChr, "93") + "warn" + Csi(escChr, "0");
        Check("multiple sequences in one output", line == built);
        Check("sequence count", line.Count("\x1B[") == 6);
        print(line);                                   // visible output (ESC bytes) for a terminal
    }
}
