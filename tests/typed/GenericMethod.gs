import lang;

interface Shape { fn Area() -> int; }
class Square : Shape {
    int side;
    public Square(int side) { this.side = side; }
    public override fn Area() -> int { return side * side; }
}
class Holder<T> where T : Shape {
    public T item;
    public Holder(T item) { this.item = item; }
    public fn Area() -> int { return item.Area(); }
}
class Picker {
    int calls;
    public Picker() { calls = 0; }
    public fn Pick<T>(T a, T b, bool first) -> T { calls = calls + 1; return first ? a : b; }
    public fn Twice() -> int { return Pick<int>(4, 5, true) + this.Pick(1, 2, false); }
    public fn Calls() -> int { return calls; }
}
class Evens {
    public Evens() {}
    public fn Contains(int x) -> bool { return x % 2 == 0; }
}

fn main() {
    Picker p = new Picker();
    print(p.Pick<int>(1, 2, true), p.Pick("a", "b", false));
    print(p.Twice(), p.Calls());
    Holder<Square> h = new Holder<Square>(new Square(3));
    print(h.Area());
    Evens e = new Evens();
    print(4 in e, 5 in e);
    List<int> xs = [10, 20, 30];
    print(20 in xs, 25 in xs);
}
