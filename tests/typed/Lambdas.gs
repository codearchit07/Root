delegate int BinOp(int a, int b);
delegate int Transform(int x);
delegate void Runnable();
delegate String Namer(int id);
delegate bool Test(String s);
class Counter {
    public int n = 10;
    public Transform cb;
    public fn make() -> Transform { return (x) => x + n; }
    public fn install(k: int) { cb = (x) => x * k + n; }
    public fn run(v: int) -> int { return cb(v); }
}
fn apply(f: Transform, v: int) -> int { return f(v); }
fn twice(f: Transform) -> Transform { return (x) => f(f(x)); }
fn adder(k: int) -> Transform { return (x) => x + k; }
fn main() {
    BinOp add = (a, b) => a + b;
    print(add(3, 4));
    Runnable r = () => { print("run"); };
    r();
    int base = 100;
    Transform t = (x) => x + base;
    base = 5;
    print(t(1), base);
    print(apply((x) => x * 2, 21));
    Namer nm = (id) => "id" + id;
    print(nm(7));
    Transform sq = (x) => { int y = x * x; return y + 1; };
    print(sq(4));
    Transform outer = (x) => { Transform inner = (y) => x + y; return inner(10); };
    print(outer(5));
    Test empty = (s) => s.Length() == 0;
    print(empty(""), empty("a"));
    Counter c = new Counter();
    Transform m = c.make(); c.n = 99; print(m(1));
    c.install(3); print(c.run(5));
    Transform plus3 = adder(3); Transform t2 = twice(plus3); print(t2(10));
    double scale = 1.5; String tag = "v";
    Namer fmt = (id) => tag + id + " " + (id * scale);
    print(fmt(4));
    long tot = 0;
    for (int i = 0; i < 100000; i++) { Transform f = (x) => x + i; tot += f(1); }
    print(tot);
}
