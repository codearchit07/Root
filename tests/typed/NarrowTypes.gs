import System;
// Static-typing semantics the typed backend implements exactly (the old VM widens narrow types / skips implicit conversions).
public class NarrowTypes {
    static fn half(int i) -> double { return i; }
    public static fn Main() {
        byte b = 100; b += 100; print(b);
        short s = 30000; s += 5000; print(s);
        uint u = 4000000000; u += 500000000; print(u);
        int x = 2147483647; x += 1; print(x);
        long y = 4611686018427387904; y += y; print(y);
        print((byte)300);
        print((int)-1.5);
        double fromI = 7 / 2; print(fromI);
        print(half(50));
        int neg = -16; print(neg >>> 28);
        String a = "foo"; print(1 + 2 + a);
    }
}
