// lang/Stack.gs — LIFO stack on a growable array.
package lang;


public class Stack<T> {
    private T[] items;
    private int count;
    public Stack() {
        this.items = new T[8];
        this.count = 0;
    }
    public fn Push(T value) {
        if (this.count == this.items.Length) {
            T[] bigger = new T[this.count * 2];
            for (int i = 0; i < this.count; i++) { bigger[i] = this.items[i]; }
            this.items = bigger;
        }
        this.items[this.count] = value;
        this.count = this.count + 1;
    }
    public fn Pop() -> T {
        if (this.count == 0) panic("Stack is empty");
        this.count = this.count - 1;
        return this.items[this.count];
    }
    public fn Peek() -> T {
        if (this.count == 0) panic("Stack is empty");
        return this.items[this.count - 1];
    }
    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
    public fn Clear() { this.count = 0; }
}
