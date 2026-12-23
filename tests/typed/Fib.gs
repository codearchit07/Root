import System;
public class Fib {
    static fn fib(int n) -> int {
        if (n < 2) return n;
        return fib(n - 1) + fib(n - 2);
    }
    public static fn Main() {
        print(fib(20));
        long sum = 0;
        for (int i = 0; i < 1000; i++) { sum += i * 3; }
        print(sum);
        double x = 1.5;
        x = x * 2 + 0.25;
        print(x);
        int a = 7; int b = 2;
        print(a / b); print(a % b); print(-a); print(a << 3); print(a >> 1); print(a & 3); print(a | 8); print(a ^ 5);
        print(a > b); print(a == b && b < 3);
        print("done");
    }
}
