// 12_math_random: the Math API, lang.Random, 64-bit bit operations.
import lang;

fn main() {
    print(Math.Sqrt(16), Math.Pow(2, 10), Math.Sin(0), Math.Cos(0), Math.PI());
    print(Math.ToRadians(180), Math.ToDegrees(Math.PI()), Math.Log(Math.E()), Math.Log10(1000), Math.Exp(1));
    print(Math.Round(2.6), Math.Sign(-7), Math.Min(3, 7), Math.Max(3, 7), Math.Clamp(15, 0, 10));
    print(Math.Hypot(3, 4), Math.Cbrt(27));

    Random rng = new Random(1234);
    print(rng.NextInt(), rng.NextInt(100), rng.NextIntRange(10, 20), rng.NextDouble(), rng.NextBool());
    int[] deck = [1, 2, 3, 4, 5, 6, 7, 8];
    rng.ShuffleInts(mut &deck);
    print(deck[0] + deck[7] > 0);

    long x = 0x12345678;
    for (long i = 0; i < 1000; i++) { x = x ^ 0x55; x = x & 0x7fffffff; x = x | 0x100; x = x << 1; x = x >> 1; }
    print(x);
}
