import System;
class BorrowRules {
    static fn Add(&int a, &int b, mut &int sum) { sum = a + b; }
    static fn Swap(mut &int a, mut &int b) { int t = a; a = b; b = t; }
    public static fn Main() {
        int x = 3;
        int y = 4;
        int s = 0;
        Add(&x, &x, mut &s);      // any number of readonly borrows of x
        print(s);
        Swap(mut &x, mut &y);     // one mutable borrow per object
        Swap(mut &x, mut &y);     // a new call, the old borrows are over
        print(x + "," + y);
    }
}
