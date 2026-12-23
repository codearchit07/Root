import lang;

class Util {
    public static fn Identity<T>(T v) -> T { return v; }
    public static fn Pick<T>(T a, T b, bool first) -> T { return first ? a : b; }
}

fn first<T>(T[] a) -> T { return a[0]; }

fn wrap<T>(T v) -> List<T> {
    List<T> l = new List<T>();
    l.Add(Util.Identity<T>(v));
    return l;
}

fn main() {
    print(Util.Identity<int>(5), Util.Identity<String>("s"), Util.Pick<double>(1.5, 2.5, false));
    int[] xs = [7, 8];
    String[] ws = ["a", "b"];
    print(first<int>(xs), first<String>(ws));
    List<String> l = wrap<String>("boxed");
    List<int> m = wrap<int>(42);
    print(l.Size(), l[0], m[0]);
}
