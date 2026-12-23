class Acc {
    public int total = 0;
    public Acc(int start) { total = start; }
    public fn Add(int k) { total += k; }
}
fn sq(x: int) -> int { return x * x; }
fn fib(n: int) -> int { if (n < 2) { return n; } return fib(n - 1) + fib(n - 2); }
fn label(a: Acc) -> String { return "acc=" + a.total; }
fn twice(s: String) -> String { return s + s; }
fn main() {
    print("sq", sq(7), "fib", fib(20));
    Acc a = new Acc(5);
    a.Add(sq(3));
    print(label(a), twice("ab"), sep: " | ");
    print("err line", file: system.stderr);
    print("tail", end: "<");
    print();
}
