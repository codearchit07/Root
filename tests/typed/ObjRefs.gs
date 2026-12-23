public class Box { public int v = 1; public fn Get() -> int { return v; } }
fn main() {
    Box c = new Box();
    print(c.Get());
    Box b = c;
    print(b == c);
    Box d = new Box();
    print(c == d);
    Box[] arr = new Box[2];
    print(arr[1].Get());
}
