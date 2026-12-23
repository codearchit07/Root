import System;
public interface IShape { fn Area() -> int; fn Name() -> String; fn Scale(double k, int times) -> double; }
public interface ICounter { fn Add(int n); fn Get() -> int; fn AddText(String s); }
public class Sq : IShape {
    protected int s;
    public Sq(int s) { this.s = s; }
    public override fn Area() -> int { return s * s; }
    public override fn Name() -> String { return "sq"; }
    public override fn Scale(double k, int times) -> double { return s * k * times; }
}
public class Cube : Sq {                       // inherits the interface implementation, overrides one method
    public Cube(int s) : base(s) { }
    public override fn Area() -> int { return 6 * s * s; }
    public override fn Name() -> String { return "cube"; }
}
public class Rc : IShape {
    int w; int h;
    public Rc(int w, int h) { this.w = w; this.h = h; }
    public override fn Area() -> int { return w * h; }
    public override fn Name() -> String { return "rc"; }
    public override fn Scale(double k, int times) -> double { return w * h * k; }
}
public class Cnt : ICounter {
    int n = 0; String log = "";
    public override fn Add(int k) { n += k; }
    public override fn AddText(String s) { log += s; n += s.Length(); }
    public override fn Get() -> int { return n; }
}
public class Scene { public IShape first; public IShape[] all; public Scene(IShape m) { first = m; all = new IShape[3]; all[0] = m; all[1] = new Rc(1, 2); all[2] = new Cube(1); } }
public class Interfaces {
    static fn Make(int k) -> IShape { if (k % 2 == 0) return new Sq(k); return new Rc(k, k + 1); }
    static fn Sum(IShape[] xs) -> int { int t = 0; for (int i = 0; i < xs.Length; i++) t += xs[i].Area(); return t; }
    public static fn Main() {
        Scene sc = new Scene(new Cube(2));
        print(sc.first.Name() + " " + sc.first.Area() + " " + Sum(sc.all));
        print(sc.all[1].Scale(1.5, 2) + " " + sc.all[0].Scale(0.5, 3));
        ICounter c = new Cnt(); c.Add(5); c.AddText("abc"); print(c.Get());
        long tot = 0;
        for (int i = 0; i < 200000; i++) { IShape s = Make(i); tot += s.Area(); }
        print(tot);
        IShape[] arr = new IShape[1]; print(arr[0].Area());
    }
}
