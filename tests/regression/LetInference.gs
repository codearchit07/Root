import System;

public class Point {
    public int X;
    public int Y;
    public Point(int x, int y) { X = x; Y = y; }
}

public class LetInference {
    public static fn Main() {
        let age = 18;
        let speed = 12.5f;
        let big = 5000000000L;
        let name = "Alpha";
        let ok = true;
        let p = new Point(3, 4);
        let arr = [1, 2, 3, 4, 5];
        let table = {"a": 1, "b": 2};

        age = age + 1;                 // reassignment keeps the inferred type (int)
        speed = speed + 0.5f;          // float
        big = big + 1L;                // long
        name = name + "!";             // String
        ok = !ok;                      // bool
        p.X = p.X + p.Y;

        let total = 0;
        for (let v in arr) total = total + v;

        print(age);
        print(speed);
        print(big);
        print(name);
        print(ok);
        print(p.X);
        print(total);
        print(table["b"]);
    }
}
