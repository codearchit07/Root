// 07_lambdas: delegates, lambdas, closures (captured by value), lambdas as arguments and return values.
delegate int BinOp(int a, int b);
delegate int Transform(int x);
delegate void Runnable();

fn apply_twice(f: Transform, x: int) -> int { return f(f(x)); }
fn adder(k: int) -> Transform { return (x) => x + k; }

fn main() {
    BinOp add = (a, b) => a + b;
    BinOp mul = (a, b) => a * b;
    print(add(3, 4), mul(3, 4));

    Runnable hello = () => { print("hello from a Runnable"); };
    hello();

    int base = 100;
    Transform add_base = (x) => x + base;
    base = 5;
    print("captured at creation:", add_base(1), "base now", base);

    Transform double_it = (x) => x * 2;
    print(apply_twice(double_it, 3), apply_twice(adder(10), 1));
    Transform sq = (x) => { int y = x * x; return y + 1; };
    Transform nested = (x) => { Transform inner = (y) => x + y; return inner(10); };
    print(sq(4), nested(5));
}
