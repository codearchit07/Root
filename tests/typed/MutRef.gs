class Box { public int v = 1; public String s = "s"; public int[] a = new int[3];
    public fn Bump(mut &int x, int by) { x += by; v += by; } }
fn swap(mut &a: int, mut &b: int) { int t = a; a = b; b = t; }
fn grow(mut &s: String, n: int) { if (n == 0) { return; } s = s + n; grow(s, n - 1); }
fn divmod(n: int, d: int, mut &q: int, mut &r: int) -> bool { if (d == 0) { return false; } q = n / d; r = n % d; return true; }
fn fill(mut &arr: int[], mut &cnt: double) { arr[0] = 9; cnt += 0.5; arr = new int[2]; arr[1] = 4; }
fn main() {
    int x = 1; int y = 2;
    swap(x, y); print(x, y);
    String s = "n"; grow(s, 3); print(s);
    int q = 0; int r = 0;
    bool ok = divmod(17, 5, q, r); print(ok, q, r);
    ok = divmod(1, 0, q, r); print(ok, q, r);
    Box b = new Box(); int[] z = new int[3]; z[1] = 7; z[2] = 8;
    swap(b.v, z[1]); print(b.v, z[1]);
    swap(z[1], z[2]); print(z[1], z[2]);
    b.Bump(mut &x, 10); print(x, b.v);
    b.Bump(mut &b.a[2], 5); print(b.a[2]);
    double c = 1.0; int[] arr = new int[5]; fill(arr, c); print(arr.Length(), arr[1], c);
    long tot = 0;
    for (int i = 0; i < 100000; i++) { int p = i; int w = 1; swap(p, w); tot += p * 2 + w; }
    print(tot);
}
