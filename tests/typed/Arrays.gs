import System;
public class Arrays {
    static fn sum(int[] a) -> int { int s = 0; for (int i = 0; i < a.Length; i++) { s += a[i]; } return s; }
    static fn filled(int n, int v) -> int[] { int[] a = new int[n]; for (int i = 0; i < n; i++) { a[i] = v + i; } return a; }
    static fn squares(int n) -> int[] { int[] r = new int[n]; for (int i = 0; i < n; i++) { r[i] = i * i; } return r; }
    static fn mean(double[] d) -> double { double t = 0.0; for (double x in d) { t += x; } return t / d.Length; }
    static fn joinAll(String[] parts) -> String { String s = ""; for (String p in parts) { s += p + ";"; } return s; }
    static fn maxOf(int[] a) -> int { int m = a[0]; for (int x in a) { if (x > m) m = x; } return m; }
    static fn sorted(int[] src) -> int[] {
        int[] a = new int[src.Length];
        for (int i = 0; i < src.Length; i++) { a[i] = src[i]; }
        for (int i = 0; i < a.Length; i++) {
            for (int j = 0; j < a.Length - 1 - i; j++) {
                if (a[j] > a[j + 1]) { int t = a[j]; a[j] = a[j + 1]; a[j + 1] = t; }
            }
        }
        return a;
    }
    public static fn Main() {
        int[] a = filled(5, 10);
        print(a.Length);
        print(sum(a));
        a[2] += 100; a[3]++; a[4] *= 2;
        print(a[2]); print(a[3]); print(a[4]);
        int[] lit = [5, 3, 9, 1, 7];
        print(maxOf(lit));
        int[] srt = sorted(lit);
        for (int x in srt) { print(x, end: ""); print(" ", end: ""); }
        print("");
        int[] sq = squares(8);
        print(sum(sq));
        double[] d = [1.5, 2.5, 3.5];
        print(mean(d));
        long[] big = new long[3]; big[0] = 10000000000; big[1] = big[0] * 2; big[2] = big[0] + big[1];
        print(big[2]);
        char[] cs = ['a', 'b', 'c'];
        print(cs[1]);
        bool[] flags = new bool[4]; flags[2] = true;
        print(flags[1]); print(flags[2]);
        String[] words = ["alpha", "beta", "gamma"];
        print(joinAll(words));
        words[1] = words[1] + "!";
        print(words[1] + words.Length);
        int[][] grid = [[0, 1, 2], [3, 4, 5], [6, 7, 8]];
        grid[1][1] = 40;
        int tot = 0; for (int i = 0; i < 3; i++) { tot += sum(grid[i]); }
        print(tot); print(grid[2][1]);
        byte[] bs = new byte[2]; bs[0] = 100; bs[0] += 100; print(bs[0]);
        float[] fs = [1.5, 2.5]; print(fs[0] + fs[1]);
        int idx = 0; int[] z = new int[3]; z[idx++] = 7; z[idx++] = 8; print(z[0] + z[1] + idx);
    }
}
