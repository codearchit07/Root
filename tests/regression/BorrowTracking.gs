import System;

public class Player { public int Hp = 10; public int Mp = 5; }

// Borrows are tracked per OBJECT and field, not per variable name (compile-time only, no runtime cost):
//   existing \ new | &        | mut &
//   none           | allowed  | allowed
//   &              | allowed  | rejected
//   mut &          | rejected | rejected
public class BorrowTracking
{
    public static fn Main()
    {
        Player p = new Player();
        Player p2 = p;                       // p2 names the SAME object as p

        mut &int hp = mut &p.Hp;             // ok
        mut &int mp = mut &p2.Mp;            // ok: a different field of the same object
        hp += 1;
        mp += 1;

        {
            // &int a = &p.Mp;                // error[GS0223]: p.Mp is already mutably borrowed through p2
        }
        print(p.Hp + " " + p.Mp);

        // mut &int again = mut &p2.Hp;      // error[GS0221]: p2.Hp is the same memory as p.Hp, already mutably borrowed
    }
}
