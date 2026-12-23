import System;

public class Player { public int Health = 100; }

// int / float / bool / struct / String : passed BY VALUE
// objects and arrays                  : passed by IMMUTABLE reference (fields / elements cannot be assigned through them)
// &T                                  : readonly reference
// mut &T                              : mutable reference, written  mut &x  at the call
public class ParamPassing
{
    static fn Inspect(Player player) { print(player.Health); }
    static fn Heal(mut &Player player) { player.Health = 100; }
    static fn Bump(int n) { n = n + 1; }                       // changes only its own copy
    static fn Inc(mut &int n) { n = n + 1; }
    static fn Fill(mut &int[] a, int v) { for (int i = 0; i < a.Length; i++) { a[i] = v; } }
    static fn Sum(int[] a) -> int { int s = 0; for (int i = 0; i < a.Length; i++) { s = s + a[i]; } return s; }

    public static fn Main()
    {
        Player p = new Player();
        p.Health = 40;
        Inspect(p);                 // 40
        Heal(mut &p);
        Inspect(p);                 // 100

        int n = 1;
        Bump(n);
        print(n);       // 1
        Inc(mut &n);
        print(n);       // 2

        int[] xs = new int[3];
        Fill(mut &xs, 4);
        print(Sum(xs)); // 12
    }
}
