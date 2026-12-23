import System;
public class StaticPrimitives {
    public static int I = 41 + 1;
    public static long L = 10000000000;
    public static double D = 1.5 * 4;
    public static bool B = !false;
    public static char C = 'q';
    public static int Computed = I * 2 + 1;
    public static fn Main() {
        print(I + " " + L + " " + D + " " + B + " " + (C == 'q') + " " + Computed);
    }
}
