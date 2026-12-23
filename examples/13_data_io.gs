// 13_data_io: json, Serializer, byte-level file io, cstring.
import json;
import io;
import lang;

struct Vec { public float x; public float y; };
class Item { public String name; public int qty; }
class Player { public String name; public int hp; public Vec pos; public Item item; }

fn len_c(s: cstring) -> int { return s.Length(); }

fn showJson(JsonValue v) {
    print(v.GetObject("a").AsNumber(), v.GetObject("b").Length(), v.GetObject("b").GetArray(1).AsString());
    print(v.HasObject("zz"), Json.Stringify(v));
}

fn writeFile(File wf) {
    byte[] header = [10, 20, 30, 40];
    wf.WriteBytes(header); wf.WriteByte((byte)99); wf.Close();
}

fn main() {
    match Json.Parse("{\"a\": 1.5, \"b\": [true, \"x\\ny\"], \"c\": {\"d\": -2e2}}") {
        Ok(v) => showJson(v),
        Err(e) => print("json error:", e),
    }

    Player p = new Player(); p.name = "Ana"; p.hp = 90; p.pos = Vec{1.5f, 2.0f};
    p.item = new Item(); p.item.name = "sword"; p.item.qty = 2;
    String j = Serializer.ToJson(p);
    Player q = cast<Player>(Serializer.FromJson("Player", j));
    print(j, q.name, q.hp, q.item.qty);
    byte[] bin = Serializer.ToBinary(p);
    Player r = cast<Player>(Serializer.FromBinary("Player", bin));
    print(bin.Length, r.name, r.pos.x);

    String path = "/tmp/gs_data_io.bin";
    match File.Open(path, "w") {
        Ok(wf) => writeFile(wf),
        Err(e) => print("open error:", e),
    }
    match File.ReadAllBytesFrom(path) {
        Ok(all) => print("file bytes:", all.Length, all[4]),
        Err(e) => print("read error:", e),
    }

    cstring c = "hello";
    String s = c;
    print(s, len_c(c), c[1], len_c("abc"));
}
