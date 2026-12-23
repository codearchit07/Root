import lang; 
fn identity<T>(T x) -> T { return x; }
fn second<A, B>((A, B) p) -> B { return p[1]; }
fn pack<T>(T x) -> (T, int) { return (x, 1); }

fn main() {
    int a = 5;
    let u = (a, 2);
    print(u[0], u[1]);
    String s = "hi";
    double d = 1.5;
    let v = (s, d * 2.0, a > 1);
    print(v[0], v[2]);

    List<(int, int)> xs = new List<(int, int)>();
    for (int i in 0..3) { xs.Add((i, i * i)); }
    for ((int, int) p in xs) { print(p[0], p[1]); }
    print(xs[2][1]);

    let (x, y) = u;
    print(x, y);
    (x, y) = (y, x);
    print(x, y);
    let (_, name, _) = (a, s, true);
    print(name);

    print(identity(7), identity("seven"), identity(identity(a) + 1));
    print(second((1, "b")));
    let k = pack(s);
    print(k[0], k[1]);
    statics();
}

public class Util {
    public static fn Twice<T>(T x) -> (T, T) { return (x, x); }
}

fn statics() {
    let (p, q) = Util.Twice(2.5);
    print(p + q);
}
