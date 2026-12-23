// lang/List.gs — a growable, dynamically-sized array (like Java's
// ArrayList / C#'s List<T>). Supports both indexer syntax
// (list[i] = value / value = list[i]) and an explicit method API
// (add/get/set/removeAt/size/contains), plus a couple of common
// convenience helpers (first/last/clear/isEmpty). Backed by a plain
// GScript array that doubles in capacity when full.
//
// Implements the shared Iterable<T> (see lang/Iterable.gs) so
// `for (T item in someList)` works directly.
package lang;


public class List<T> : Iterable<T> {
    private T[] items;
    private int Count;
    private int cap;

    public List() {
        this.cap = 8;
        this.Count = 0;
        this.items = new T[this.cap];
    }

    private fn EnsureCapacity(int needed) {
        if (needed <= this.cap) return;
        int newCap = this.cap * 2;
        if (newCap < needed) newCap = needed;
        T[] bigger = new T[newCap];
        for (int i = 0; i < this.Count; i++) {
            bigger[i] = this.items[i];
        }
        this.items = bigger;
        this.cap = newCap;
    }

    private fn CheckBounds(int i) {
        if (i < 0 || i >= this.Count) {
            panic("List index " + i + " out of range (size=" + this.Count + ")");
        }
    }

    public fn Add(T value) {
        this.EnsureCapacity(this.Count + 1);
        this.items[this.Count] = value;
        this.Count = this.Count + 1;
    }

    public fn Get(int i) -> T {
        this.CheckBounds(i);
        return this.items[i];
    }

    public fn Set(int i, T value) {
        this.CheckBounds(i);
        this.items[i] = value;
    }

    public fn InsertAt(int i, T value) {
        if (i < 0 || i > this.Count) {
            panic("List insert index " + i + " out of range (size=" + this.Count + ")");
        }
        this.EnsureCapacity(this.Count + 1);
        for (int j = this.Count; j > i; j--) {
            this.items[j] = this.items[j - 1];
        }
        this.items[i] = value;
        this.Count = this.Count + 1;
    }

    public fn RemoveAt(int i) -> T {
        this.CheckBounds(i);
        T removed = this.items[i];
        for (int j = i; j < this.Count - 1; j++) {
            this.items[j] = this.items[j + 1];
        }
        this.Count = this.Count - 1;
        return removed;
    }

    public fn Contains(T value) -> bool {
        for (int i = 0; i < this.Count; i++) {
            if (this.items[i] == value) return true;
        }
        return false;
    }

    public fn IndexOf(T value) -> int {
        for (int i = 0; i < this.Count; i++) {
            if (this.items[i] == value) return i;
        }
        return -1;
    }

    public fn Size() -> int {
        return this.Count;
    }

    public fn IsEmpty() -> bool {
        return this.Count == 0;
    }

    public fn Clear() {
        this.Count = 0;
    }

    public fn First() -> T {
        this.CheckBounds(0);
        return this.items[0];
    }

    public fn Last() -> T {
        this.CheckBounds(this.Count - 1);
        return this.items[this.Count - 1];
    }

    // ── Indexer syntax: list[i] = value; value = list[i]; ─────────────
    public fn operator[](int i) -> T {
        return this.Get(i);
    }
    public fn operator[]=(int i, T value) {
        this.Set(i, value);
    }

    // ── Iterable<T> — see this file's header comment. Lets
    //    `for (T item in someList)` work directly, instead of needing
    //    an index-based `for (int i = 0; i < someList.size(); i++)`
    //    loop. Uses PUBLIC accessors (get/size), not direct field
    //    access, since ListIterator is a separate class from List.
    public override fn Iterator() -> Iterator<T> {
        return new ListIterator<T>(this);
    }
}

// Companion iterator for List<T> — a simple index-based cursor over
// the list's PUBLIC api (get/size), so it works regardless of how
// List<T> stores its elements internally.
public class ListIterator<T> : Iterator<T> {
    private List<T> source;
    private int pos;

    public ListIterator(List<T> source) {
        this.source = source;
        this.pos = 0;
    }

    public override fn HasNext() -> bool {
        return this.pos < this.source.Size();
    }

    public override fn Next() -> T {
        T value = this.source.Get(this.pos);
        this.pos = this.pos + 1;
        return value;
    }
}
