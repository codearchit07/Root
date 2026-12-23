fn swap((int, String) p) -> (String, int) {
    return (p[1], p[0]);
}

fn main() {
    (int, String) t = (1, "a");
    print(t[0], t[1], t.Size());
    (String, int) s = swap(t);
    print(s[0], s[1]);
    let l = (2, true, "x");
    print(l[0] + 1, l[1], l[2], l.Size());
    int n = 40;
    (long, double, int, char) q = (n, n, n + 2, 'z');
    print(q[0] + 1, q[2], q[3], q.Size());
    ((int, int), String) nest = ((3, 4), "n");
    print(nest[0][0] + nest[0][1], nest[1]);
    t = (7, "seven");
    print(t.Item0, t[1]);
}
