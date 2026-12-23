// 05_structs_enums: structs are values (copy on assign/pass), constructors, literals, enums, sizeof.
struct Vec { public int x; public int y; public Vec(int a, int b) { x = a; y = b; } };
struct Cell { public int a = 7; public int b; public Cell() { print("Cell() runs"); } };
enum Color { Red, Green = 5, Blue }

fn bump(v: Vec) { v.x = 999; }
fn color_name(c: Color) -> String {
    if (c == Color.Red) { return "red"; }
    if (c == Color.Green) { return "green"; }
    return "blue";
}

fn main() {
    Vec a = Vec{3, 4};
    Vec b = a;
    b.x = 10;
    bump(a);
    print(a.x, b.x);

    Cell m;
    Cell n{};
    Cell o = Cell{};
    Cell q = m;
    q.a = 9;
    print(m.a, q.a);

    Color c = Color.Green;
    print(c == Color.Green, (int)Color.Blue, color_name(c), color_name(Color.Red));
    print(sizeof(int), sizeof(char), sizeof(Vec), sizeof(String));
}
