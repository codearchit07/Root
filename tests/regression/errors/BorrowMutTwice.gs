// expect-error: GS0221
class BorrowMutTwice {
    static fn Swap(mut &int a, mut &int b) { int t = a; a = b; b = t; }
    public static fn Main() {
        int x = 1;
        Swap(mut &x, mut &x);
    }
}
