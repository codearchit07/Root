constexpr fn fib(int n) -> int { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
constexpr fn sum(int n) -> int {
    int s = 0;
    for (int i = 1; i <= n; i++) { s += i; }
    return s;
}
constexpr int N = fib(20);
constexpr NAME = "G" + "#";
static_assert(sum(10) == 55, "sum is wrong");

class Shape { public Shape() {} public fn Area() -> int { return 1; } }

fn describe<T>(T x) -> String {
    if constexpr (is_same<T, String>()) { return "text of length " + str(x.Length()); }
    else if constexpr (is_integral<T>()) { return "integer " + str(x + 1); }
    else if constexpr (has_method<T>("Area")) { return "area " + str(x.Area()); }
    else { return "other"; }
}

fn main() {
    constexpr int big = N * 2;
    int[] a = new int[sum(3)];
    print(N, big, NAME, a.Length, sum(100));
    print(describe(41));
    print(describe("abc"));
    print(describe(new Shape()));
    print(describe(true));
    if constexpr (sizeof(int) == 4) { print("int is 4 bytes"); }
}
