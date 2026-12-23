enum Shape {
    Circle(int),
    Rect(int, int),
    Empty,
}

fn area(Shape s) -> int {
    return match s {
        Circle(r) => r * r * 3,
        Rect(w, h) => w * h,
        Empty => 0,
    };
}

fn main() {
    Shape a = Shape.Circle(2);
    Shape b = Shape.Rect(3, 4);
    Shape c = Shape.Empty();
    print(area(a), area(b), area(c));
    match b {
        Circle(r) => print("circle", r),
        _ => print("other"),
    }
    int k = match a { Circle(r) => r + 100, Rect(w, h) => 0, Empty => 1 };
    print(k);
}
