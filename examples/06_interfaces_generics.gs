// 06_interfaces_generics: interfaces, polymorphism, custom Iterable, generic classes and generic methods.
import lang;

interface IShape { fn Area() -> int; fn Name() -> String; }
class Sq : IShape {
    int s;
    public Sq(int s) { this.s = s; }
    public override fn Area() -> int { return s * s; }
    public override fn Name() -> String { return "sq"; }
}
class Rc : IShape {
    int w; int h;
    public Rc(int w, int h) { this.w = w; this.h = h; }
    public override fn Area() -> int { return w * h; }
    public override fn Name() -> String { return "rc"; }
}

class Range : Iterable<int> {
    private int start; private int end;
    public Range(int start, int end) { this.start = start; this.end = end; }
    public override fn Iterator() -> Iterator<int> { return new RangeIterator(this.start, this.end); }
}
class RangeIterator : Iterator<int> {
    private int current; private int end;
    public RangeIterator(int start, int end) { this.current = start; this.end = end; }
    public override fn HasNext() -> bool { return this.current < this.end; }
    public override fn Next() -> int { int v = this.current; this.current++; return v; }
}

class Box<T> {
    private T value;
    public Box(T v) { this.value = v; }
    public fn Get() -> T { return this.value; }
}
class Util {
    public static fn Identity<T>(T v) -> T { return v; }
    public static fn Pick<T>(T a, T b, bool first) -> T { return first ? a : b; }
}

fn main() {
    IShape[] shapes = [new Sq(3), new Rc(2, 5)];
    int total = 0;
    for (IShape s in shapes) { print(s.Name(), s.Area()); total += s.Area(); }
    print("total", total);

    int sum = 0;
    for (int n in new Range(1, 6)) { sum += n; }
    print("range sum", sum);

    Box<int> bi = new Box<int>(42);
    Box<String> bs = new Box<String>("boxed");
    print(bi.Get(), bs.Get(), Util.Identity<int>(5), Util.Pick<String>("a", "b", false));
}
