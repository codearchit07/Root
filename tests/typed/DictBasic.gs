import lang;

fn main() {
    Dictionary<String, int> d = new Dictionary<String, int>();
    d.Put("math", 90); d.Put("art", 88); d.Put("pe", 70);
    d["music"] = 95;
    print(d.Size(), d.Get("art"), d["music"], d.ContainsKey("pe"), d.ContainsKey("zz"));
    d.Put("art", 100);
    print(d.GetOrDefault("art", 0), d.GetOrDefault("none", -1), d.Remove("pe"), d.Remove("pe"), d.Size());
    for (Pair<String, int> e in d) { print(e.First, e.Second); }
    Optional<int> o = d.TryGet("math");
    print(o.HasValue(), o.Get(), d.TryGet("zz").HasValue());
    Dictionary<int, int> sq = new Dictionary<int, int>();
    for (int i = 0; i < 200; i++) sq.Put(i, i * i);
    int sum = 0;
    for (int i = 0; i < 200; i += 7) sum += sq.Get(i);
    print(sq.Size(), sum);
    for (int i = 0; i < 100; i++) sq.Remove(i);
    print(sq.Size(), sq.ContainsKey(50), sq.ContainsKey(150), sq.Get(199));
    Dictionary<double, String> f = new Dictionary<double, String>();
    f.Put(1.5, "x"); f.Put(2.5, "y");
    print(f.Get(2.5), f.Size());
}
