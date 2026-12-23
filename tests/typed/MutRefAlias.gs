class Box { public int v = 1; public String s = "a"; public int[] a = new int[2]; }
fn peek(mut &x: int, mut &b: Box) { x = 5; print("inside:", b.v); b.v = 77; print("after write via object:", x); }
fn churn(mut &s: String, n: int) {
    for (int i = 0; i < n; i++) { String junk = "junk" + i; if (i % 1000 == 0) { s = s + "."; } }
}
fn inc(mut &x: int) { x++; x += 2; }
fn twice(mut &x: int) { inc(x); inc(x); }
fn setElem(mut &e: int, mut &arr: int[]) { e = 42; print(arr[1]); arr[1] = 43; print(e); }
fn both(mut &a: int, mut &b: int) { a = 1; b = 2; print(a, b); }
fn main() {
    Box b = new Box();
    peek(b.v, b);
    print(b.v);
    churn(b.s, 20000); print(b.s.Length());
    int n = 0; twice(n); print(n);
    int[] arr = new int[3]; setElem(arr[1], arr); print(arr[1]);
    int z = 9; both(z, z); print(z);
    long tot = 0;
    for (int i = 0; i < 100000; i++) { int k = i; inc(k); tot += k; }
    print(tot);
}
