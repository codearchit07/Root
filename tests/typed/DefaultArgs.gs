fn greet(String name = "world", int times = 1, String mark = "!") -> String {
    String s = "";
    for (int i = 0; i < times; i++) s = s + "hi " + name + mark + " ";
    return s;
}

class Box {
    public int w;
    public int h;
    public Box(int w = 2, int h = 3) { this.w = w; this.h = h; }
    public fn Area(int scale = 1) -> int { return this.w * this.h * scale; }
    public static fn Make(int side = 4) -> Box { return new Box(side, side); }
}

fn main() {
    print(greet());
    print(greet("ann"));
    print(greet("bob", 2));
    print(greet(times: 3));
    print(greet(mark: "?", name: "zed"));
    Box a = new Box();
    Box b = new Box(h: 10);
    Box c = new Box(5);
    print(a.Area(), b.Area(), c.Area(), a.Area(scale: 4), Box.Make().Area(), Box.Make(3).Area(2));
}
