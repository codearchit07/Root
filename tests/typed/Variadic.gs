class Pack<T...> {
    public T... Item;
    public Pack(T... a) { this.Item... = a...; }
    public fn Count() -> int { return sizeof...(T); }
}

fn count<T...>(T... args) -> int { return sizeof...(T); }

fn show<T...>(T... args) {
    for (x in args) { print(x, end: " "); }
    print();
}

fn forward<T...>(String label, T... args) {
    print(label, args..., sep: "|");
}

fn walk<H, T...>(H head, T... rest) {
    print(head);
    if constexpr (sizeof...(T) > 0) { walk(rest...); }
}

fn main() {
    print(count(), count(1), count(1, "a", true, 2.5, 'c'));
    show(1, "two", true);
    forward("v", 3, 4);
    walk(7, "eight", false);
    Pack<int, String> p = new Pack<int, String>(5, "five");
    print(p.Item0, p.Item1, p.Count());
    let t = (1, "b", 3, 4, 5, 6);
    print(t.Size(), t[1], t[5]);
    let (a, b, c, d, e) = (1, 2, 3, 4, 5);
    print(a + b + c + d + e);
}
