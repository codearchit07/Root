import lang;

fn main() {
    List<int> l = new List<int>();
    for (int i = 0; i < 20; i++) l.Add(i * i);
    l[3] = 100;
    print(l.Size(), l[3], l.Get(19), l.Contains(81), l.IndexOf(49));
    List<String> s = new List<String>();
    s.Add("a"); s.Add("b");
    print(s[0] + s[1], s.Size());
    print(Math.Sqrt(16.0), Math.Pow(2.0, 10.0), Math.Floor(2.7), Math.Max(3.0, 9.0));
}
