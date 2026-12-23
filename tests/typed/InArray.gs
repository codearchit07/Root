fn main() {
    int[] a = [10, 20, 30];
    String[] s = ["x", "yy"];
    double[] d = [1.5, 2.5];
    char[] c = ['a', 'b'];
    bool[] b = [true, true];
    long[] l = [5000000000, 7];
    print(20 in a, 99 in a, "yy" in s, "z" in s, 2.5 in d, 3.5 in d);
    print('b' in c, 'z' in c, true in b, false in b, 7 in l, 5000000000 in l);
    int target = 30;
    if (target in a) print("found", target);
    print((1 + 9) in a);
}
