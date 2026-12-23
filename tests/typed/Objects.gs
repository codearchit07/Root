import System;
public class Shape {
    protected int sides = 0;
    public String name = "shape";
    public Shape(int s) { sides = s; }
    public fn Area() -> int { return 0; }
    public fn Describe() -> String { return name + ":" + sides + ":" + Area(); }
}
public class Rect : Shape {
    private int w;
    private int h;
    public Rect(int w, int h) : base(4) { this.w = w; this.h = h; name = "rect"; }
    public override fn Area() -> int { return w * h; }
}
public class Sq : Rect {
    public Sq(int s) : base(s, s) { name = "sq"; }
}
public class Node {
    public int val; public Node next; public bool last;
    public Node(int v) { val = v; last = true; }
    public Node(int v, Node n) { val = v; next = n; last = false; }
}
public class Objects {
    public static fn Main() {
        Shape a = new Shape(3);
        Shape b = new Rect(2, 5);
        Shape c = new Sq(4);
        print(a.Describe()); print(b.Describe()); print(c.Describe());
        Node head = new Node(0);
        for (int i = 0; i < 5; i++) head = new Node(i, head);
        int sum = 0;
        Node p = head;
        while (!p.last) { sum += p.val; p = p.next; }
        print(sum);
        b.name += "!"; print(b.name);
        Rect r = new Rect(1, 1); r.name = "x"; print(r.Describe());
    }
}
