import lang;

fn main() {
    let ages = {"Alice": 30, "Bob": 25};
    print("dict", ages.Get("Alice"), ages.ContainsKey("Zed"), ages.Size());
    Dictionary<int, String> names = {1: "one", 2: "two", 3: "three"};
    print(names[2], names.Size());
    HashMap<String, double> prices = {"tea": 2.5, "milk": 1.25};
    double total = 0.0;
    for (Pair<String, double> p in prices) total += p.Second;
    print(total);
}
