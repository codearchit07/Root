// prelude/Array.gs: `new C[n]` for a class C builds every element (see gs_lower.h).
fn zz_array<T>(int n) -> T[] {
    T[] a = new T[n];
    for (int i = 0; i < n; i++) { a[i] = new T(); }
    return a;
}
