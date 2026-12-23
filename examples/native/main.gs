// G# side. Build the library (see plugin.cpp), then from the GS root:
//   ./gsc examples/native/main.gs -o main.gsrc && ./gsvm main.gsrc
import lang;

public static class Native {
    public static native fn Hypot(double x, double y) -> double;
    public static native fn Increment(mut &int counter);
    public static native fn Scale(int[] values, int k);
    public static native fn CountUpper(String text) -> long;
    public static native fn Factorial(int n) -> Result<long, String>;
}

class Point {
    public int x;
    public int y;
    public Point(int x, int y) { this.x = x; this.y = y; }
    public native fn Move(int dx, int dy);
}

fn show(Result<long, String> r) {
    match r {
        Ok(v) => { print("ok", v); }
        Err(e) => { print("error:", e); }
    }
}

fn main() {
    match System.load("./examples/native/libdemo.so") {
        Ok(done) => { print("loaded"); }
        Err(why) => { panic(why); }
    }

    print(Native.Hypot(3.0, 4.0));

    int counter = 41;
    Native.Increment(mut &counter);
    print(counter);

    int[] values = [1, 2, 3];
    Native.Scale(values, 10);
    print(values[0], values[1], values[2]);

    print(Native.CountUpper("Hello World"));

    Point p = new Point(1, 2);
    p.Move(10, 20);
    print(p.x, p.y);

    show(Native.Factorial(5));
    show(Native.Factorial(-1));
}
