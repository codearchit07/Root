import lang;

fn main() {
    Random r = new Random(42);
    int x = r.NextInt(100);
    print(x >= 0 && x < 100);
    int[] v = [1, 2, 3, 4, 5];
    r.ShuffleInts(mut &v);
    print(Arrays.Sum(v));
    StringBuilder sb = new StringBuilder();
    sb.Append("ab");
    sb.Append("cd");
    print(sb.ToString());
    print(Strings.Join(["x", "y"], "-") + Strings.Left("hello", 2));
}
