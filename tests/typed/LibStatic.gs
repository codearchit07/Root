import lang;

fn main() {
    int[] a = [5, 3, 9, 1, 7];
    Arrays.Sort(mut &a);
    print(Arrays.Format(a));
    print(Arrays.Sum(a), Arrays.Max(a), Arrays.Min(a));
    print(MathUtil.Gcd(12, 18), MathUtil.Lcm(4, 6), MathUtil.Clamp(15, 0, 10));
    print(Arrays.BinarySearch(a, 7));
}
