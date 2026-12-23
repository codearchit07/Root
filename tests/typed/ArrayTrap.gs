import System;
public class ArrayTrap {
    public static fn Main() {
        int[] a = new int[5];
        print("before");
        a[5] = 1;
        print("never printed");
    }
}
