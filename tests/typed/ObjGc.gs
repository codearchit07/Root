import System;
public class Item {
    public int id; public String tag; public Item next; public bool end;
    public Item(int i) { id = i; tag = "t" + i; end = true; }
    public Item(int i, Item n) { id = i; tag = "t" + i; next = n; end = false; }
    public virtual fn Weight() -> int { return id % 7; }
}
public class Heavy : Item {
    public double scale = 2.0;
    public Heavy(int i) : base(i) { }
    public override fn Weight() -> int { return id % 7 * 3; }
}
public class ObjGc {
    public static fn Main() {
        Item keep = new Item(-1);
        long total = 0;
        for (int i = 0; i < 300000; i++) {
            Item it = (i % 3 == 0) ? new Heavy(i) : new Item(i);
            total += it.Weight();
            if (i % 1000 == 0) keep = new Item(i, keep);
        }
        int n = 0; long ids = 0;
        Item p = keep;
        while (!p.end) { n++; ids += p.id; print(p.tag); p = p.next; if (n == 3) break; }
        print(total); print(n);
        int cnt = 0; p = keep;
        while (!p.end) { cnt++; ids += p.id; p = p.next; }
        print(cnt); print(ids);
    }
}
