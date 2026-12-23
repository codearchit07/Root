// lang/Queue.gs — FIFO queue on a circular array (O(1) Enqueue/Dequeue).
package lang;


public class Queue<T> {
    private T[] items;
    private int head;
    private int count;
    public Queue() {
        this.items = new T[8];
        this.head = 0;
        this.count = 0;
    }
    public fn Enqueue(T value) {
        int cap = this.items.Length;
        if (this.count == cap) {
            T[] bigger = new T[cap * 2];
            for (int i = 0; i < this.count; i++) { bigger[i] = this.items[(this.head + i) % cap]; }
            this.items = bigger;
            this.head = 0;
            cap = cap * 2;
        }
        this.items[(this.head + this.count) % cap] = value;
        this.count = this.count + 1;
    }
    public fn Dequeue() -> T {
        if (this.count == 0) panic("Queue is empty");
        T v = this.items[this.head];
        this.head = (this.head + 1) % this.items.Length;
        this.count = this.count - 1;
        return v;
    }
    public fn Peek() -> T {
        if (this.count == 0) panic("Queue is empty");
        return this.items[this.head];
    }
    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
    public fn Clear() { this.head = 0; this.count = 0; }
}
