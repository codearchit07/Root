// lang/Deque.gs: double-ended queue on a circular array.
package lang;

public class Deque<T> {
    private T[] items;
    private int head;
    private int count;
    public Deque() { this.items = new T[8]; this.head = 0; this.count = 0; }
    private fn Grow() {
        if (this.count < this.items.Length) return;
        T[] bigger = new T[this.count * 2];
        for (int i = 0; i < this.count; i++) { bigger[i] = this.items[(this.head + i) % this.count]; }
        this.items = bigger;
        this.head = 0;
    }
    public fn PushBack(T v) { this.Grow(); this.items[(this.head + this.count) % this.items.Length] = v; this.count = this.count + 1; }
    public fn PushFront(T v) {
        this.Grow();
        this.head = (this.head + this.items.Length - 1) % this.items.Length;
        this.items[this.head] = v;
        this.count = this.count + 1;
    }
    public fn PopFront() -> T {
        if (this.count == 0) panic("Deque is empty");
        T v = this.items[this.head];
        this.head = (this.head + 1) % this.items.Length;
        this.count = this.count - 1;
        return v;
    }
    public fn PopBack() -> T {
        if (this.count == 0) panic("Deque is empty");
        this.count = this.count - 1;
        return this.items[(this.head + this.count) % this.items.Length];
    }
    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
}
