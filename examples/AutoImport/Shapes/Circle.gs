package Shapes;
// No `import Shapes;` anywhere: a package imports its own siblings automatically.
public class Circle {
    public static fn Area(int r) -> int { return Helper.Square(r) * 3; }   // Helper lives in Helper.gs
}
