import lang;

fn first(List<int> l) -> int {
    return l[5];
}

fn main() {
    List<int> l = new List<int>();
    l.Add(1);
    print("before");
    print(first(l));
    print("never printed");
}
