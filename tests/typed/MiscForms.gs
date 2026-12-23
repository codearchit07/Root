struct Pt { public int x; public double y; public bool b; };

fn main() {
    print(sizeof(int), sizeof(char), sizeof(Pt), sizeof(String), sizeof(long));
    print(r"raw \n stays \t here");
    int vowels = 0;
    for (char c in "education") { if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') vowels++; }
    print("vowels", vowels);
    for (let ch in "go") print(ch, end: "|");
    print("");
}
