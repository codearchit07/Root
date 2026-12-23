package Examples;

import System;

public class Player
{
    public int Health = 100;
    public int Armor = 50;
    public int Level = 1;
}

// Local references: `mut &T name = mut &place;` is a mutable borrow, `&T name = &place;` a readonly one.
public class RefLocals
{
    public static fn Main()
    {
        Player player = new Player();

        mut &int health = mut &player.Health;
        health -= 25;

        print(player.Health); // 75

        mut &int armor = mut &player.Armor;   // a different field: allowed next to 'health'
        armor += 10;

        print(player.Armor);  // 60

        print(player.Level);  // 1
    }
}
