import System;
import lang;
public class Collections {
    public static fn Main() {
        Stack<int> s = new Stack<int>(); s.Push(1); s.Push(2);
        print(s.Pop() + " " + s.Size());
        Queue<String> q = new Queue<String>(); q.Enqueue("a"); q.Enqueue("b");
        print(q.Dequeue() + " " + q.Size());
        HashSet<int> h = new HashSet<int>(); h.Add(3); h.Add(3); h.Add(4);
        print(h.Size());
        Pair<int, String> p = new Pair<int, String>(5, "x");
        print(p.First + p.Second);
        Optional<int> o = new Optional<int>(9);
        print(o.Get() + " " + o.HasValue());
    }
}
