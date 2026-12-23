class Limits {
    public static constexpr int Page = 4 * 1024;
    constexpr int Pages = 8;
    public static constexpr long Mb = 1048576;
    public static constexpr long Bytes = Mb * Page * 2;
    public static constexpr fn Square(int n) -> int { return n * n; }
    public fn Total() -> int { return Page * Pages; }
    public Limits() {}
}
constexpr long Big = 5000000000;
constexpr uint Max32 = 0 - 1;
constexpr ulong Max64 = 0 - 1;
constexpr int Sq = Limits.Square(12);
static_assert(Limits.Bytes > 8000000000, "wide");

fn main() {
    print(Big, Big * 2, Max32, Max64);
    print(Limits.Page, Limits.Bytes, Sq, new Limits().Total(), Limits.Square(3));
    constexpr long local = Big + 1;
    long y = local * 3;
    print(y);
}
