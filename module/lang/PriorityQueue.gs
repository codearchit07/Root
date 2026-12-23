// lang/PriorityQueue.gs: binary min-heap. Works for numbers, String and classes with CompareTo.
package lang;

public class PriorityQueue<T> {
    private T[] items;
    private int count;
    public PriorityQueue() { this.items = new T[8]; this.count = 0; }
    private fn Less(T a, T b) -> bool {
        if constexpr (is_same<T, String>()) { return a.CompareTo(b) < 0; }
        else if constexpr (has_method<T>("CompareTo")) { return a.CompareTo(b) < 0; }
        else { return a < b; }
    }
    public fn Push(T value) {
        if (this.count == this.items.Length) {
            T[] bigger = new T[this.count * 2];
            for (int k = 0; k < this.count; k++) { bigger[k] = this.items[k]; }
            this.items = bigger;
        }
        int i = this.count;
        this.count = this.count + 1;
        while (i > 0) {
            int parent = (i - 1) / 2;
            if (!this.Less(value, this.items[parent])) break;
            this.items[i] = this.items[parent];
            i = parent;
        }
        this.items[i] = value;
    }
    public fn Pop() -> T {
        if (this.count == 0) panic("PriorityQueue is empty");
        T top = this.items[0];
        this.count = this.count - 1;
        T last = this.items[this.count];
        int i = 0;
        while (2 * i + 1 < this.count) {
            int c = 2 * i + 1;
            if (c + 1 < this.count && this.Less(this.items[c + 1], this.items[c])) c = c + 1;
            if (!this.Less(this.items[c], last)) break;
            this.items[i] = this.items[c];
            i = c;
        }
        if (this.count > 0) this.items[i] = last;
        return top;
    }
    public fn Peek() -> T { if (this.count == 0) panic("PriorityQueue is empty"); return this.items[0]; }
    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
}
