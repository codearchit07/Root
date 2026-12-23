fn main() {
    print("hello", 42, 3.5, true, 'x');
    print("a", "b", "c", sep: "-");
    print("no newline", end: "");
    print();
    print("to stderr", file: system.stderr);
    print("x", 1, end: "!\n", sep: "=", flush: true);
    int n = 5;
    print("n is", n * 2);
}
