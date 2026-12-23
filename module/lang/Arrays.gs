// lang/Arrays.gs: helpers for T[], written once; the compiler specialises each use (`if constexpr` picks the comparison).
package lang;

public static class Arrays {
    public static fn Less<T>(T a, T b) -> bool {
        if constexpr (is_same<T, String>()) { return a.CompareTo(b) < 0; }
        else if constexpr (has_method<T>("CompareTo")) { return a.CompareTo(b) < 0; }
        else { return a < b; }
    }
    public static fn Swap<T>(mut &T[] a, int i, int j) { T t = a[i]; a[i] = a[j]; a[j] = t; }

    // quicksort: median-of-three, recurses into the smaller side
    public static fn Sort<T>(mut &T[] a) { Arrays.SortRange<T>(mut &a, 0, a.Length - 1); }
    public static fn SortRange<T>(mut &T[] a, int lo, int hi) {
        while (lo < hi) {
            int mid = lo + (hi - lo) / 2;
            if (Arrays.Less<T>(a[mid], a[lo])) Arrays.Swap<T>(mut &a, mid, lo);
            if (Arrays.Less<T>(a[hi], a[lo])) Arrays.Swap<T>(mut &a, hi, lo);
            if (Arrays.Less<T>(a[hi], a[mid])) Arrays.Swap<T>(mut &a, hi, mid);
            T pivot = a[mid];
            Arrays.Swap<T>(mut &a, mid, hi);
            int i = lo;
            for (int j = lo; j < hi; j++) {
                if (Arrays.Less<T>(a[j], pivot)) { Arrays.Swap<T>(mut &a, i, j); i++; }
            }
            Arrays.Swap<T>(mut &a, i, hi);
            if (i - lo < hi - i) { Arrays.SortRange<T>(mut &a, lo, i - 1); lo = i + 1; }
            else { Arrays.SortRange<T>(mut &a, i + 1, hi); hi = i - 1; }
        }
    }
    public static fn BinarySearch<T>(T[] a, T key) -> int {
        int lo = 0; int hi = a.Length - 1;
        while (lo <= hi) {
            int mid = (lo + hi) / 2;
            if (a[mid] == key) return mid;
            if (Arrays.Less<T>(a[mid], key)) lo = mid + 1; else hi = mid - 1;
        }
        return -1;
    }
    public static fn IndexOf<T>(T[] a, T key) -> int {
        for (int i = 0; i < a.Length; i++) { if (a[i] == key) return i; }
        return -1;
    }
    public static fn Contains<T>(T[] a, T key) -> bool { return Arrays.IndexOf<T>(a, key) >= 0; }
    public static fn Fill<T>(mut &T[] a, T value) { for (int i = 0; i < a.Length; i++) { a[i] = value; } }
    public static fn Reverse<T>(mut &T[] a) {
        int i = 0; int j = a.Length - 1;
        while (i < j) { Arrays.Swap<T>(mut &a, i, j); i++; j--; }
    }
    public static fn CopyOf<T>(T[] a, int n) -> T[] {
        T[] r = new T[n];
        for (int i = 0; i < n && i < a.Length; i++) { r[i] = a[i]; }
        return r;
    }
    public static fn Equals<T>(T[] a, T[] b) -> bool {
        if (a.Length != b.Length) return false;
        for (int i = 0; i < a.Length; i++) { if (a[i] != b[i]) return false; }
        return true;
    }
    public static fn Max<T>(T[] a) -> T {
        T m = a[0];
        for (int i = 1; i < a.Length; i++) { if (Arrays.Less<T>(m, a[i])) m = a[i]; }
        return m;
    }
    public static fn Min<T>(T[] a) -> T {
        T m = a[0];
        for (int i = 1; i < a.Length; i++) { if (Arrays.Less<T>(a[i], m)) m = a[i]; }
        return m;
    }
    public static fn Sum<T>(T[] a) -> T {
        static_assert(is_integral<T>() || is_floating<T>(), "Arrays.Sum needs numbers");
        T s = a[0];
        for (int i = 1; i < a.Length; i++) { s = s + a[i]; }
        return s;
    }
    public static fn Format<T>(T[] a) -> String {
        String r = "[";
        for (int i = 0; i < a.Length; i++) { if (i > 0) r = r + ", "; r = r + str(a[i]); }
        return r + "]";
    }
}
