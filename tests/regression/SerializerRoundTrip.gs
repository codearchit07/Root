import System;
import lang;
public struct Vec { public float x; public float y; };
public class Item { public String name; public int qty; public Item next; }
public class Player { public String name; public int hp; public double score; public bool alive; public Vec pos; public int[] tags; public Item item; }
public class SerializerRoundTrip {
    public static fn Main() {
        Player p = new Player();
        p.name = "Ana \"A\""; p.hp = 90; p.score = 12.5; p.alive = true;
        p.pos = Vec{1.5f, 2.0f}; p.tags = new int[3]; p.tags[1] = 7;
        p.item = new Item(); p.item.name = "sword"; p.item.qty = 2;
        String j = Serializer.ToJson(p);
        print(j);
        Player q = cast<Player>(Serializer.FromJson("Player", j));
        print(q.name + " " + q.hp + " " + q.pos.x + " " + q.tags[1] + " " + q.item.name);
        byte[] b = Serializer.ToBinary(p);
        print(b.Length);
        Player r = cast<Player>(Serializer.FromBinary("Player", b));
        print(r.name + " " + r.score + " " + r.alive + " " + r.item.qty);
    }
}
