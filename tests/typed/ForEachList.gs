import lang;

fn main() {
    List<int> nums = [1, 2, 3, 4, 5, 6];
    nums.Add(7);
    int total = 0;
    for (int n in nums) { total += n; }
    print("list", nums.Size(), total);
    List<String> words = new List<String>();
    words.Add("a"); words.Add("bb"); words.Add("ccc");
    String joined = "";
    for (let w in words) {
        if (w == "bb") continue;
        joined = joined + w;
    }
    print(joined);
    int[] arr = [10, 20, 30];
    int s = 0;
    for (int x in arr) s += x;
    print(s);
    for (int a in nums) {
        for (String b in words) { if (a == 2 && b == "ccc") print("pair", a, b); }
    }
}
