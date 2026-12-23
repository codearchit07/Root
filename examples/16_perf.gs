// 16_perf: allocation pressure (GC), a tight arithmetic loop, a cached Collatz search.
import lang;

class Point {
    int X; int Y;
    Point(int x, int y) { this.X = x; this.Y = y; }
    fn Sum() -> int { return this.X + this.Y; }
}

fn longest_collatz(limit: int) -> int {
    let cache = new Dictionary<int, int>();
    cache.Put(1, 0);
    let best = 1; let best_len = 0;
    for (int n in 1..(limit + 1)) {
        let x = n; let steps = 0;
        while (!cache.ContainsKey(x)) { if (x % 2 == 0) { x /= 2; } else { x = 3 * x + 1; } steps++; }
        let len = steps + cache.Get(x);
        cache.Put(n, len);
        if (len > best_len) { best = n; best_len = len; }
    }
    return best;
}

fn main() {
    long total = 0;
    for (int i in 0..3000000) {
        Point a = new Point(i, i + 1);
        Point b = new Point(a.Sum(), i);
        total = total + b.Sum();
    }
    print("allocation total =", total);

    long acc = 0;
    for (int i in 0..50000000) { acc += i % 7; }
    print("loop total =", acc);
    print("longest collatz under 100000 starts at", longest_collatz(100000));
}
