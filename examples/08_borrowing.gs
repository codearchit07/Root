// 08_borrowing: parameters are readonly borrows unless `mut &`; mut & is a real reference to the variable, field or element.
class Player { public int Health = 100; }
struct V { public int a; public int b; };

fn inspect(p: Player) { print("health", p.Health); }
fn heal(mut &p: Player) { p.Health = 100; }
fn bump(n: int) { n = n + 1; }
fn inc(mut &n: int) { n = n + 1; }
fn twice(mut &n: int) { inc(mut &n); inc(mut &n); }
fn swap(mut &a: int, mut &b: int) { int t = a; a = b; b = t; }
fn add(&a: int, &b: int, mut &sum: int) { sum = a + b; }
fn fill(mut &a: int[], v: int) { for (int i = 0; i < a.Length; i++) { a[i] = v; } }

fn main() {
    Player p = new Player(); p.Health = 40;
    inspect(p); heal(mut &p); inspect(p);

    int n = 1;
    bump(n); print(n);
    inc(mut &n); print(n);
    twice(mut &n); print(n);

    int x = 3; int y = 4; int s = 0;
    add(&x, &x, mut &s); print(s);
    swap(mut &x, mut &y); print(x, y);

    int[] xs = new int[3]; fill(mut &xs, 4); print(xs[0] + xs[1] + xs[2]);
    inc(mut &xs[1]); print(xs[1]);
    V v{1, 2}; v.a += 10; print(v.a);
    print(p.Health);
}
