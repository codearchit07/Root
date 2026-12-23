import System;
// garbage arrays and strings in a loop must be collected (the run would exhaust memory otherwise)
public class ArrayGc {
    static fn churn(int rounds) -> int {
        int total = 0;
        for (int r = 0; r < rounds; r++) {
            int[] t = new int[1000];
            t[r % 1000] = r;
            String[] w = ["x" + r, "y" + r];
            total += t.Length + w[0].Length();
        }
        return total;
    }
    public static fn Main() {
        print(churn(300000));
        int[] keep = new int[10];
        for (int i = 0; i < 10; i++) { keep[i] = i * i; }
        print(churn(100000));
        print(keep[9]);
    }
}
