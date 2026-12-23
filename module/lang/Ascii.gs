// lang/Ascii.gs: ASCII character tests and case changes.
package lang;

public static class Ascii {
    public static fn IsDigit(char c) -> bool { return c >= '0' && c <= '9'; }
    public static fn IsUpper(char c) -> bool { return c >= 'A' && c <= 'Z'; }
    public static fn IsLower(char c) -> bool { return c >= 'a' && c <= 'z'; }
    public static fn IsLetter(char c) -> bool { return Ascii.IsUpper(c) || Ascii.IsLower(c); }
    public static fn IsSpace(char c) -> bool { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
}
