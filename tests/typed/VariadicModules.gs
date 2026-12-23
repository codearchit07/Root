import vtest;

fn all<T...>(T... args) -> bool { return (... && args); }
fn any<T...>(T... args) -> bool { return (args || ...); }
fn prod<T...>(T... args) -> int { return (args * ... * 1); }
fn squares<T...>(T... args) -> int { return ((args * args) + ...); }
fn diff<T...>(T... args) -> int { return (... - args); }
fn rdiff<T...>(T... args) -> int { return (args - ...); }

interface Shape { fn Area() -> int; }
class Sq : Shape { int s; public Sq(int s) { this.s = s; } public override fn Area() -> int { return s * s; } }
fn area<T>(T x) -> int where T : Shape { return x.Area(); }

fn show<U>(U x) { print("show", x); }
class Box<T> {
    public T v;
    public Box(T v) { this.v = v; }
    public fn Show() { show<T>(v); show(v); }
}

fn main() {
    let b = new Bundle(5, "five", true);
    print(b.Item0, b.Item1, b.Item2, b.Count());
    print(total(1, 2, 3), total(), joined(1, "-", 2));
    print(all(), all(true, false), any(), any(false, true));
    print(prod(2, 3, 4), squares(1, 2, 3), diff(10, 2, 3), rdiff(10, 2, 3));
    print(area(new Sq(3)));
    let x = new Box(41);
    Box<String> y = new Box<String>("hi");
    x.Show(); y.Show();
}
