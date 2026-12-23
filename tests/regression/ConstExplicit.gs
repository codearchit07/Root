import System;

public class Box { public int v = 7; }

public class ConstExplicit {
    static fn Twice(const x: int) -> int { return x * 2; }

    public fn Show() {
        const k: long = 5000000000L;
        print(k);
    }

    public static fn Main() {
        const maxHealth: int = 100;
        const gravity: double = 9.81;
        const label: String = "Alpha";
        const flag: bool = true;
        const box: Box = new Box();
        const arr: int[] = [1, 2, 3];
        print(maxHealth);
        print(gravity);
        print(label);
        print(flag);
        print(box.v + arr[2]);
        print(Twice(maxHealth));
        if (flag) {
            const inner: String = "nested";
            print(inner);
        }
        for (const start: int = 3; false; ) { }
        new ConstExplicit().Show();
    }
}
