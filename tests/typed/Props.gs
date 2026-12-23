import System;
public enum Level { Low, Mid = 10, High }
public abstract class Animal {
    public abstract String Sound { get; }
    public virtual int Legs { get { return 4; } }
    public String Name { get; set; }
    public int Age { get; private set; }
    public Level Rank { get; set; } = Level.Mid;
    protected fn Birthday() { Age++; }
    public fn Describe() -> String { return Name + " says " + Sound + " on " + Legs + " legs, age " + Age + ", rank " + (int)Rank; }
    public fn Grow() { Birthday(); Rank = Level.High; }
}
public class Dog : Animal { public override String Sound { get { return "woof"; } } public Dog(String n) { Name = n; } }
public class Bird : Animal { public override String Sound { get { return "tweet"; } } public override int Legs { get { return 2; } } }
public struct Pt { public int X { get; set; } public int Y { get; set; } public int Sum { get { return X + Y; } } };
public class Counter { static int _n = 0; public static int Next { get { _n++; return _n; } } public static int Peek { get { return _n; } } }
public class Node { public Node Next { get; set; } public int V { get; set; } }
public class Props {
    static fn Bump(Level l) -> Level { if (l == Level.Low) return Level.Mid; return Level.High; }
    public static fn Main() {
        Animal a = new Dog("rex"); a.Grow(); print(a.Describe());
        Animal b = new Bird(); b.Name = "tweety"; print(b.Describe());
        Pt p = Pt{1, 2}; p.X += 10; Pt q = p; q.Y = 100; print(p.Sum + " " + q.Sum);
        print(Counter.Next + Counter.Next + Counter.Peek);
        Node n = new Node(); n.V = 1; n.Next = new Node(); n.Next.V = 2;
        print(n.V + n.Next.V);
        Level[] ls = new Level[3]; ls[0] = Level.Low; ls[1] = Bump(ls[0]); ls[2] = Bump(ls[1]);
        print((int)ls[0] + " " + (int)ls[1] + " " + (int)ls[2] + " " + (ls[2] == Level.High));
        long tot = 0;
        for (int i = 0; i < 200000; i++) { Node m = new Node(); m.V = i; m.Next = n; tot += m.V + m.Next.V; }
        print(tot);
    }
}
