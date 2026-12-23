// expect-error: GS0228
class MutArgPlain {
    static fn Inc(mut &int n) { n = n + 1; }
    public static fn Main() { int x = 1; Inc(x); }
}
