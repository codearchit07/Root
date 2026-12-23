// 09_collections: List, Stack, Queue, HashSet, Optional, Pair, tuples, Dictionary, HashMap, literals, iteration.
import lang;

fn main() {
    List<int> nums = [1, 2, 3, 4, 5, 6];
    nums.Add(7);
    int total = 0;
    for (int n in nums) { total += n; }
    print("list", nums.Size(), total);

    Stack<int> st = new Stack<int>(); st.Push(1); st.Push(2);
    print("stack", st.Pop(), st.Size());
    Queue<String> q = new Queue<String>(); q.Enqueue("a"); q.Enqueue("b");
    print("queue", q.Dequeue(), q.Size());
    HashSet<int> hs = new HashSet<int>(); hs.Add(3); hs.Add(3); hs.Add(4);
    print("set", hs.Size());
    Pair<int, String> pr = new Pair<int, String>(5, "x");
    print("pair", pr.First, pr.Second);
    Optional<int> o = new Optional<int>(9);
    print("optional", o.HasValue(), o.Get());

    let ages = {"Alice": 30, "Bob": 25};
    print("dict", ages.Get("Alice"), ages.ContainsKey("Zed"));
    Dictionary<String, int> scores = new Dictionary<String, int>();
    scores.Put("math", 90); scores.Put("art", 88);
    for (Pair<String, int> entry in scores) { print(entry.First, entry.Second); }
    HashMap<String, int> hm = new HashMap<String, int>(); hm.Put("k", 1);
    print("hashmap", hm.Get("k"));

    (int, int) point = (10, 20);
    (String, int, bool) person = ("Alice", 25, true);
    print(point[0], point[1], person[0], person[2], person.Size());
}
