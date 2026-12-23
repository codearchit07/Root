import vtest;

class Tag<T, U> {
    public T v;
    fn init(T v) { this.v = v; }
}
class Point {
    public int x;
    public fn init() { x = 5; }
}
fn make() -> Tag<int, String> { return new Tag(9); }
fn take(Tag<int, bool> t) -> int { return t.v; }

fn main() {
    print(sumOfFour(), Report.Line());
    Tag<int, String> a = new Tag(1);
    print(a.v, make().v, take(new Tag(3)));
    print(new Point().x);
}
