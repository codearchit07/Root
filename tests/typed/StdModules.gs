import lang;

fn main() {
    double[] d = [2.5, 1.0, 3.5];
    Arrays.Sort(mut &d);
    print(d[0], d[2], Arrays.Max(d) > 3.0);
    String[] w = ["pear", "apple", "fig"];
    Arrays.Sort(mut &w);
    print(Arrays.Format(w), Arrays.BinarySearch(w, "fig"), Arrays.IndexOf(w, "kiwi"));
    int[] n = [5, 2, 9, 1];
    Arrays.Reverse(mut &n);
    print(Arrays.Format(n), Arrays.Sum(n), Arrays.Format(Arrays.CopyOf(n, 2)));
    PriorityQueue<int> q = new PriorityQueue<int>();
    for (int i = 0; i < 20; i++) { q.Push((i * 7) % 20); }
    print(q.Pop(), q.Pop(), q.Pop(), q.Size());
    Deque<String> dq = new Deque<String>();
    for (int i = 0; i < 10; i++) { dq.PushBack(str(i)); }
    dq.PushFront("x");
    print(dq.PopFront(), dq.PopFront(), dq.PopBack(), dq.Size());
    print(Ascii.IsDigit('7'), Ascii.IsLetter('7'), MathUtil.Max(3, 8), MathUtil.Clamp(15, 0, 10));
    Debug.Assert(n.Length == 4, "length");
    Debug.Assert(1 > 2, "boom");
}
