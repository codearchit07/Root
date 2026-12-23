// lang/HashSet.gs — set of unique values (array-backed, linear lookup; fine for small sets).
package lang;

public class HashSet<T> {
    private T[] items;
    private int count;
    public HashSet() {
        this.items = new T[8];
        this.count = 0;
    }
    private fn IndexOf(T value) -> int {
        for (int i = 0; i < this.count; i++) { if (this.items[i] == value) return i; }
        return -1;
    }
    public fn Add(T value) -> bool {
        if (this.IndexOf(value) >= 0) return false;
        if (this.count == this.items.Length) {
            T[] bigger = new T[this.count * 2];
            for (int i = 0; i < this.count; i++) { bigger[i] = this.items[i]; }
            this.items = bigger;
        }
        this.items[this.count] = value;
        this.count = this.count + 1;
        return true;
    }
    public fn Remove(T value) -> bool {
        int i = this.IndexOf(value);
        if (i < 0) return false;
        this.items[i] = this.items[this.count - 1];
        this.count = this.count - 1;
        return true;
    }
    public fn Contains(T value) -> bool { return this.IndexOf(value) >= 0; }
    public fn At(int index) -> T { return this.items[index]; }
    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
    public fn Clear() { this.count = 0; }
}
