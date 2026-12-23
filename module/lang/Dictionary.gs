// lang/Dictionary.gs: Dictionary<K, V> is an insertion-ordered hash table written in plain G# (no natives).
// Keys: integers, bool, char, enums, floats and String (hash(key) + ==). A missing key in Get/[] stops the program (panic);
// use TryGet (an Optional), ContainsKey or GetOrDefault when the key may be absent. Iterating gives Pair<K, V> entries.
package lang;

public class Dictionary<K, V> : Iterable<Pair<K, V> > {
    private K[] keys;
    private V[] vals;
    private int[] hashes;
    private int[] next;
    private bool[] live;
    private int[] buckets;
    private int used;
    private int count;

    public Dictionary() { this.Init(8); }

    private fn Init(int cap) {
        this.keys = new K[cap];
        this.vals = new V[cap];
        this.hashes = new int[cap];
        this.next = new int[cap];
        this.live = new bool[cap];
        this.buckets = new int[cap * 2];
        for (int i = 0; i < cap * 2; i++) this.buckets[i] = -1;
        this.used = 0;
        this.count = 0;
    }

    private fn Slot(int h) -> int { return (h & 2147483647) % this.buckets.Length; }

    private fn Find(K key, int h) -> int {
        int i = this.buckets[this.Slot(h)];
        while (i >= 0) {
            if (this.live[i] && this.hashes[i] == h && this.keys[i] == key) return i;
            i = this.next[i];
        }
        return -1;
    }

    // Rebuilds the table with room for `cap` entries, dropping removed entries and keeping the insertion order.
    private fn Rebuild(int cap) {
        K[] oldKeys = this.keys;
        V[] oldVals = this.vals;
        int[] oldHashes = this.hashes;
        bool[] oldLive = this.live;
        int oldUsed = this.used;
        this.Init(cap);
        for (int i = 0; i < oldUsed; i++) {
            if (oldLive[i]) this.Insert(oldKeys[i], oldVals[i], oldHashes[i]);
        }
    }

    private fn Insert(K key, V value, int h) {
        int e = this.used;
        this.keys[e] = key;
        this.vals[e] = value;
        this.hashes[e] = h;
        this.live[e] = true;
        int s = this.Slot(h);
        this.next[e] = this.buckets[s];
        this.buckets[s] = e;
        this.used = e + 1;
        this.count = this.count + 1;
    }

    public fn Put(K key, V value) {
        int h = hash(key);
        int i = this.Find(key, h);
        if (i >= 0) { this.vals[i] = value; return; }
        if (this.used == this.keys.Length) {
            int cap = this.keys.Length;
            if (this.count * 2 >= cap) cap = cap * 2;
            this.Rebuild(cap);
        }
        this.Insert(key, value, h);
    }

    public fn Set(K key, V value) { this.Put(key, value); }

    public fn Get(K key) -> V {
        int i = this.Find(key, hash(key));
        if (i < 0) panic("Dictionary: key not found");
        return this.vals[i];
    }

    public fn GetOrDefault(K key, V fallback) -> V {
        int i = this.Find(key, hash(key));
        if (i < 0) return fallback;
        return this.vals[i];
    }

    public fn TryGet(K key) -> Optional<V> {
        int i = this.Find(key, hash(key));
        if (i < 0) return new Optional<V>();
        return new Optional<V>(this.vals[i]);
    }

    public fn ContainsKey(K key) -> bool { return this.Find(key, hash(key)) >= 0; }

    public fn Remove(K key) -> bool {
        int h = hash(key);
        int i = this.Find(key, h);
        if (i < 0) return false;
        this.live[i] = false;
        this.count = this.count - 1;
        return true;
    }

    public fn Size() -> int { return this.count; }
    public fn IsEmpty() -> bool { return this.count == 0; }
    public fn Clear() { this.Init(8); }

    public fn Keys() -> List<K> {
        List<K> r = new List<K>();
        for (int i = 0; i < this.used; i++) { if (this.live[i]) r.Add(this.keys[i]); }
        return r;
    }

    public fn Values() -> List<V> {
        List<V> r = new List<V>();
        for (int i = 0; i < this.used; i++) { if (this.live[i]) r.Add(this.vals[i]); }
        return r;
    }

    public fn KeyAt(int entry) -> K { return this.keys[entry]; }
    public fn ValueAt(int entry) -> V { return this.vals[entry]; }
    public fn IsLive(int entry) -> bool { return this.live[entry]; }
    public fn Slots() -> int { return this.used; }

    public override fn Iterator() -> Iterator<Pair<K, V> > {
        return new DictionaryIterator<K, V>(this);
    }
}

public class DictionaryIterator<K, V> : Iterator<Pair<K, V> > {
    private Dictionary<K, V> dict;
    private int pos;

    public DictionaryIterator(Dictionary<K, V> dict) {
        this.dict = dict;
        this.pos = 0;
        this.SkipRemoved();
    }

    private fn SkipRemoved() {
        while (this.pos < this.dict.Slots() && !this.dict.IsLive(this.pos)) this.pos = this.pos + 1;
    }

    public override fn HasNext() -> bool { return this.pos < this.dict.Slots(); }

    public override fn Next() -> Pair<K, V> {
        Pair<K, V> e = new Pair<K, V>(this.dict.KeyAt(this.pos), this.dict.ValueAt(this.pos));
        this.pos = this.pos + 1;
        this.SkipRemoved();
        return e;
    }
}

public class HashMap<K, V> : Dictionary<K, V> {
    public HashMap() = default;
}
