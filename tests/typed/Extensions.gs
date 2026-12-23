class Cell {
    public int v;
    public Cell() { v = 1; }
}
class Box<T> { public T item; public int n; public Box() { n = 2; } }

extension int {
    fn Double() -> int { return this * 2; }
    fn Plus(int k) -> int { return this + k; }
    fn Quad() -> int { return this.Double().Double(); }
}
extension String { fn Shout() -> String { return this + "!"; } }
extension Cell { fn Bump(int by) { this.v = this.v + by; } }

fn main() {
    int x = 5;
    print(x.Double(), x.Plus(3), x.Quad(), "hi".Shout());
    Cell[] cells = new Cell[3];
    cells[1].Bump(10);
    print(cells[0].v, cells[1].v, cells[2].v, cells.Length);
    Box<int>[] boxes = new Box<int>[2];
    print(boxes[1].n);
}
