// 01_basics: fn main, print (sep/end/file/flush), let, operators, loops, ranges, `in`, ternary, casts.
fn square(x: int) -> int { return x * x; }
fn fib(n: int) -> int { if (n < 2) { return n; } return fib(n - 1) + fib(n - 2); }

fn main() {
    print("hello", 42, 3.5, true, 'x');
    print("a", "b", "c", sep: "-");
    print("no newline", end: "");
    print();
    print("to stderr", file: system.stderr);
    print("flushed", flush: true);

    let a = 10; let b = 0.5; let flag = true; let name = "g#";
    print(a, b, flag, name);

    int total = 0;
    for (int i in 0..5) { total += i; }
    int j = 0;
    while (j < 3) { j++; }
    print("sum 0..4 =", total, "j =", j);
    print(j > 2 ? "big" : "small", square(7), fib(10));

    print(7 / 2, 7 % 2, 7.0 / 2, (double)7 / 2, (int)3.9);
    print(1 << 4, 0xFF & 0x0F, 5 ^ 1, 6 | 1);
    print('e' in "Hello", 3 in [1, 2, 3]);

    for (let c in "abc") { print(c, end: " "); }
    print();
    for (int k = 0; k < 10; k++) {
        if (k == 2) { continue; }
        if (k == 4) { break; }
        print(k, end: " ");
    }
    print();
}
