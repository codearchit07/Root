fn pair() -> (int, String) { return (7, "seven"); }

fn main() {
    print(Math.Min(3, 7), Math.Max(3, 7), Math.Abs(-4), Math.Sign(-7), Math.Clamp(15, 0, 10));
    print(Math.Min(1, 2.5), Math.Max(2.5, 1), Math.Abs(-2.5), Math.Sign(0.5));
    print(Math.ToDegrees(Math.ToRadians(180.0)), Math.Sqrt(49.0));
    print(Math.Max(7, 2) / 2);
    let (n, name) = pair();
    print(n, name, pair().Size());
}
